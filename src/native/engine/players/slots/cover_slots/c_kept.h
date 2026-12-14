/* Cover slots, kept C part (C in both builds: cover_slots.h includes it at its place, the Rust build's
 * rust.h at its end): the readers' wrappers table, the pins (X4EXPECT has no Rust form), the page near the
 * image, the entry jumps and trampolines, arm, the tick check and the restore (RESHAPE CORE-REQUESTS:
 * cover_slots). The wrappers are the Rust readers by their C names. */

static void *const pcov_wrappers[PCOV_READS] = {(void *)pcov_ui_ability, (void *)pcov_ui_coverable,
                                                (void *)pcov_ui_can, (void *)pcov_ui_cover};

/* A read's head as the running build has it (x4/builds.h X4EXPECT: its RIP-relative load moved). */
#define PCOV_HEAD(i) \
    ((const unsigned char *)X4EXPECT(pcov_reads[i].rva, pcov_reads[i].head, pcov_reads[i].length))
static int pcov_check_pins(const unsigned char *base) {
    for (unsigned i = 0; i < PCOV_PIN_COUNT; i++) {
        if (!hash_ok(X4B(base, pcov_pins[i].rva), pcov_pins[i].size, pcov_pins[i].sha)) {
            pin_failed_rva = pcov_pins[i].rva;
            return 0;
        }
    }
    for (unsigned i = 0; i < PCOV_READS; i++) {
        if (!hash_ok(X4B(base, pcov_reads[i].rva), pcov_reads[i].size, pcov_reads[i].sha) ||
            memcmp(X4B(base, pcov_reads[i].rva), PCOV_HEAD(i), pcov_reads[i].length)) {
            pin_failed_rva = pcov_reads[i].rva;
            return 0;
        }
    }
    return 1;
}
static unsigned char *pcov_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(0x1000000u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x60000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, PCOV_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < PCOV_READS;
                 i++) { /* the entry jumps, and the moved displacement back to its target */
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(pcov_reads[i].rva) + 5);
                if (d <= INT32_MIN + 0x10000 || d >= INT32_MAX - 0x10000) {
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
/* Stub i: jmp [rip] to the wrapper; trampoline i: the head (its displacement moved), jmp [rip] behind it. 0:
 * a displacement that does not reach. */
static int pcov_write_entry(unsigned char *p, unsigned i) {
    memset(p, 0xcc, PCOV_STRIDE);
    pview_abs_jump(p, pcov_wrappers[i]);
    unsigned char *t = p + 0x20;
    const unsigned n = pcov_reads[i].length;
    memcpy(t, PCOV_HEAD(i), n);
    if (pcov_reads[i].rip) {
        int32_t old = 0;
        memcpy(&old, t + pcov_reads[i].rip, 4);
        const int64_t moved =
                (int64_t)old + ((int64_t)(intptr_t)(X4P(pcov_reads[i].rva)) - (int64_t)(intptr_t)t);
        if (moved < INT32_MIN || moved > INT32_MAX) {
            return 0;
        }
        const int32_t value = (int32_t)moved;
        memcpy(t + pcov_reads[i].rip, &value, 4);
    }
    pview_abs_jump(t + n, X4P(pcov_reads[i].rva) + n);
    return 1;
}
static void pcov_uninstall(void) {
    for (unsigned i = 0; i < PCOV_READS; i++) {
        if (pcov_on[i] && pview_cas(pcov_reads[i].rva, pcov_patched[i], PCOV_HEAD(i), 5)) {
            pcov_on[i] = 0;
        }
    }
    int left = 0;
    for (unsigned i = 0; i < PCOV_READS; i++) {
        left |= pcov_on[i];
    }
    if (!left) {
        pcov_installed = 0;
    } else {
        pcov_why = "restore";
    }
}
static int pcov_install(void) {
    if (!pcov_page) {
        pcov_page = pcov_alloc_page();
    }
    if (!pcov_page) {
        pcov_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(pcov_page, PCOV_PAGE, PAGE_READWRITE, &old)) {
        pcov_why = "page";
        return 0;
    }
    memset(pcov_page, 0xcc, PCOV_PAGE);
    for (unsigned i = 0; i < PCOV_READS; i++) {
        if (!pcov_write_entry(pcov_page + i * PCOV_STRIDE, i)) {
            VirtualProtect(pcov_page, PCOV_PAGE, PAGE_EXECUTE_READ, &ignored);
            pcov_why = "displacement";
            return 0;
        }
    }
    if (!VirtualProtect(pcov_page, PCOV_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        pcov_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pcov_page, PCOV_PAGE);
    for (unsigned i = 0; i < PCOV_READS; i++) {
        pcov_original[i] = pcov_page + i * PCOV_STRIDE + 0x20;
    }
    pcov_installed = 1; /* the wrappers answer for X4 from the first jump on */
    for (unsigned i = 0; i < PCOV_READS; i++) {
        const int32_t rel =
                (int32_t)((intptr_t)(pcov_page + i * PCOV_STRIDE) - (intptr_t)(X4P(pcov_reads[i].rva) + 5));
        pcov_patched[i][0] = 0xe9;
        memcpy(pcov_patched[i] + 1, &rel, 4);
        if (!pview_cas(pcov_reads[i].rva, PCOV_HEAD(i), pcov_patched[i], 5)) {
            pcov_uninstall();
            pcov_installed = 0;
            pcov_why = "entry";
            return 0;
        }
        pcov_on[i] = 1;
    }
    return 1;
}
/* Every gate tick: each entry still jumps to this page (else stop 246, entry_lost). */
static int pcov_check(void) {
    if (!pcov_installed) {
        return 1;
    }
    for (unsigned i = 0; i < PCOV_READS; i++) {
        unsigned char now[5];
        if (!read_local(X4P(pcov_reads[i].rva), now, 5) || memcmp(now, pcov_patched[i], 5)) {
            pcov_why = "entry_lost";
            return 0;
        }
    }
    return 1;
}
static void pcov_fns_init(void) {
    pcov_base = image;
    pcov_fn.occupied = (void **(*)(void *, void **))(X4P(PCOV_OCCUPIED));
    pcov_fn.ability = (unsigned char *(*)(void *, void *))(X4P(PCOV_ABILITY));
    pcov_fn.defaults = (unsigned char *(*)(void *))(X4P(PCOV_DEFAULTS));
    pcov_fn.stance_can = (unsigned char (*)(void *))(X4P(PCOV_STANCE_CAN));
    pcov_fn.stance_set = (void (*)(void *, void *))(X4P(PCOV_STANCE_SET));
    pcov_fn.stance_off = (void (*)(void *))(X4P(PCOV_STANCE_OFF));
    pcov_fn.notice = (void (*)(void *, int, int, int, void *))(X4P(PCOV_NOTICE));
    pcov_fn.ctrl_defaults = (unsigned char *(*)(void *))(X4P(PCOV_CTRL_DEFAULTS));
}
/* gate.cover_slots(): before the snapshot load and the first admitted frame, on the UI thread, with the stock
 * slots, the presentation and the UI replay's flight family armed; 1 armed. */
static int pcov_arm(void) {
    if (pcov_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        pcov_why = "late";
        return 0;
    }
    if (!(uirep_families & UIREP_FAMILY_FLIGHT) || !uirep_fn.find) {
        pcov_why = "needs_flight_family";
        return 0;
    }
    if (!pcov_pins_checked) {
        pcov_pins_checked = pcov_check_pins(image) ? 1 : -1;
    }
    if (pcov_pins_checked != 1) {
        pcov_why = "pins";
        return 0;
    }
    void **vt = (void **)(X4P(0x2b84a98u)); /* U::Ship's vtable: slot 723 as the readers expect it */
    pcov_coverable_fn = vt[PCOV_SLOT_COVERABLE];
    if (pcov_coverable_fn != (void *)(X4P(PCOV_COVERABLE_FN))) {
        pin_failed_rva = PCOV_COVERABLE_FN;
        pcov_why = "pins";
        return 0;
    }
    pcov_fns_init();
    if (!pcov_install()) {
        return 0;
    }
    pcov_armed = 1;
    pcov_why = "-";
    return 1;
}
