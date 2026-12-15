/* The creation-time stores of lstr_clock_classes: each the pass time's read and its store (no
 * RIP-relative bytes). */
typedef struct {
    uint32_t at;
    uint8_t len;
    unsigned char bytes[8];
} lstr_code_pin;
static const lstr_code_pin lstr_clock_pins[] = {
        {0xec5b6du, 7, {0x48, 0x8b, 0x88, 0x00, 0x02, 0x00, 0x00}},
        {0xec5b74u, 7, {0x48, 0x89, 0x8b, 0x88, 0x00, 0x00, 0x00}},
        {0xec6176u, 7, {0x48, 0x8b, 0x88, 0x00, 0x02, 0x00, 0x00}},
        {0xec617du, 4, {0x48, 0x89, 0x4e, 0x20}},
        {0xec6284u, 7, {0x48, 0x8b, 0x88, 0x00, 0x02, 0x00, 0x00}},
        {0xec628bu, 4, {0x49, 0x89, 0x49, 0x20}},
        {0xec6562u, 8, {0xf2, 0x0f, 0x10, 0x80, 0x00, 0x02, 0x00, 0x00}},
        {0xec656au, 4, {0xf2, 0x0f, 0x58, 0x05}},
        {0xec6572u, 8, {0xf2, 0x0f, 0x11, 0x86, 0x90, 0x00, 0x00, 0x00}},
        {0xec6926u, 7, {0x48, 0x8b, 0x88, 0x00, 0x02, 0x00, 0x00}},
        {0xec692du, 4, {0x48, 0x89, 0x4b, 0x18}},
        {0xec69bdu, 7, {0x48, 0x8b, 0x88, 0x00, 0x02, 0x00, 0x00}},
        {0xec69c4u, 4, {0x48, 0x89, 0x4b, 0x60}},
        {0xec6a82u, 7, {0x48, 0x8b, 0x88, 0x00, 0x02, 0x00, 0x00}},
        {0xec6a89u, 4, {0x48, 0x89, 0x4b, 0x60}},
        {0xec6d53u, 7, {0x48, 0x8b, 0x81, 0x00, 0x02, 0x00, 0x00}},
        {0xec6d5au, 7, {0x48, 0x89, 0x82, 0xb8, 0x00, 0x00, 0x00}},
        {0xec6d61u, 7, {0x48, 0x8b, 0x81, 0x00, 0x02, 0x00, 0x00}},
        {0xec6d68u, 7, {0x48, 0x89, 0x82, 0xc0, 0x00, 0x00, 0x00}},
        {0xed8586u, 7, {0x48, 0x8b, 0x90, 0x00, 0x02, 0x00, 0x00}},
        {0xed8596u, 4, {0x48, 0x89, 0x51, 0x18}},
        {0xed23e8u, 7, {0x48, 0x8b, 0x88, 0x00, 0x02, 0x00, 0x00}},
        {0xed23efu, 4, {0x48, 0x89, 0x4f, 0x20}}};
#define LSTR_CLOCK_PINS ((unsigned)(sizeof(lstr_clock_pins) / sizeof(*lstr_clock_pins)))
#define LSTR_CHASE_ADD 0xec656au /* addsd xmm0,[rip+d]: d reaches 45.0 */
static int lstr_clock_pinned(void) {
    for (unsigned i = 0; i < LSTR_CLOCK_PINS; i++) {
        if (memcmp(X4P(lstr_clock_pins[i].at), lstr_clock_pins[i].bytes, lstr_clock_pins[i].len)) {
            return 0;
        }
    }
    int32_t rel = 0;
    memcpy(&rel, X4P(LSTR_CHASE_ADD + 4u), 4);
    double add = 0;
    memcpy(&add, X4P(LSTR_CHASE_ADD) + 8 + rel,
           8); /* this build's own constant (an unnamed .rdata RVA has no 9.00 map) */
    return add == 45.0;
}
static int lstr_pins(void) {
    if (!image || memcmp(X4P(LSTR_ENTRY), lstr_pin, LSTR_PIN) || !lstr_clock_pinned()) {
        return 0;
    }
    for (unsigned i = 0; i < 3; i++) {
        int32_t rel = 0;
        const unsigned at = lstr_callers[i];
        if (X4P(at)[0] != 0xe8) {
            return 0;
        }
        memcpy(&rel, X4P(at + 1u), 4);
        if (X4REL(at + 5u, rel) != LSTR_ENTRY) {
            return 0;
        }
    }
    return 1;
}
static unsigned char *lstr_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(LSTR_ENTRY)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(LSTR_ENTRY));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void lstr_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
/* gate.load_steer(mode): 1 on, 2 observe, 0 off. Before the snapshot load, on the frame thread (the
 * entry is one aligned 16-byte block: one exchange). 1: as asked. */
static int lstr_arm(int mode) {
    if (mode == LSTR_OFF) {
        if (lstr_installed && view_cas_bytes(LSTR_ENTRY, lstr_patched, lstr_pin, 5)) {
            lstr_installed = 0;
        }
        if (lstr_installed) {
            lstr_why = "restore";
            return 0;
        }
        lstr_why = "off";
        lstr_mode = LSTR_OFF;
        return 1;
    }
    lstr_mode = mode == LSTR_OBSERVE ? LSTR_OBSERVE : LSTR_ON;
    if (lstr_installed) {
        return 1;
    }
    /* a new install is a new session's load: its own counts and rows */
    lstr_counts.calls = lstr_counts.keyed = lstr_counts.unmapped = lstr_counts.drew = lstr_counts.passed =
            lstr_counts.failures = lstr_counts.dropped = lstr_counts.timed = lstr_counts.untimed = 0;
    lstr_counts.set = 0;
    lstr_counts.nrows = 0;
    if (!lstr_pins()) {
        lstr_why = "pins";
        lstr_mode = LSTR_OFF;
        return 0;
    }
    if (!lstr_page && !(lstr_page = lstr_alloc_page())) {
        lstr_why = "page";
        lstr_mode = LSTR_OFF;
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(lstr_page, 0x1000, PAGE_READWRITE, &old)) {
        lstr_why = "page";
        lstr_mode = LSTR_OFF;
        return 0;
    }
    memset(lstr_page, 0xcc, 0x1000);
    lstr_abs_jump(lstr_page + LSTR_STUB, (const void *)lstr_entry);
    memcpy(lstr_page + LSTR_TRAMPOLINE, lstr_pin, LSTR_HEAD);
    lstr_abs_jump(lstr_page + LSTR_TRAMPOLINE + LSTR_HEAD, X4P(LSTR_ENTRY) + LSTR_HEAD);
    if (!VirtualProtect(lstr_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        lstr_why = "page";
        lstr_mode = LSTR_OFF;
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), lstr_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(lstr_page + LSTR_STUB) - (intptr_t)(X4P(LSTR_ENTRY) + 5));
    lstr_patched[0] = 0xe9;
    memcpy(lstr_patched + 1, &rel, 4);
    if (!view_cas_bytes(LSTR_ENTRY, lstr_pin, lstr_patched, 5)) {
        lstr_why = "entry";
        lstr_mode = LSTR_OFF;
        return 0;
    }
    lstr_installed = 1;
    lstr_why = "-";
    return 1;
}
/* At the gate's stop: X4's entry back (the counts stay for the stop's status). */
static void lstr_restore(void) {
    if (lstr_installed) {
        const int mode = lstr_mode;
        lstr_arm(LSTR_OFF);
        if (lstr_installed) {
            lstr_mode = mode;
        }
    }
}
/* 1 while the entry is ours (or the hook is off). */
static int lstr_intact(void) {
    return !lstr_installed || !memcmp(X4P(LSTR_ENTRY), lstr_patched, 5);
}
