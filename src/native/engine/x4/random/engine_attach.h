/* Controller attachment uses the same draw function as the recurring refresh. */
/* mov r8, r12; jmp [rip]; abs64 erng_attach_draw */
static void erng_write_attach_trampoline(unsigned char *p) {
    static const unsigned char code[9] = {0x4d, 0x8b, 0xc4, 0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)erng_attach_draw;
    memcpy(p, code, 9);
    memcpy(p + 9, &t, 8);
}
static int erng_attach_trampoline_ok(const unsigned char *p) {
    unsigned char want[17];
    erng_write_attach_trampoline(want);
    return p && !memcmp(p, want, 17);
}
static int32_t erng_attach_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(ERNG_ATTACH_SITE) + 5));
}
/* 0 original, 1 ours, -1 anything else. */
static int erng_attach_state(void) {
    unsigned char now[5];
    if (!read_local(X4P(ERNG_ATTACH_SITE), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == erng_attach_rel(X4P(ERNG_DRAW))) {
        return 0;
    }
    if (erng_page && d == erng_attach_rel(erng_page + ERNG_ATTACH_TRAMPOLINE)) {
        return 1;
    }
    return -1;
}
/* The ship survives in r12, the thread word goes in rcx, and the game clock follows the draw. */
static int erng_attach_pins(void) {
    return erng_attach_state() >= 0 && !memcmp(X4P(0xea90ab), "\x4c\x8b\x67\x28", 4) &&
           !memcmp(X4P(0xea90cc), "\xb9\x18\x03\x00\x00\x49\x03\xcf", 8) &&
           !memcmp(X4P(0xea90e1), "\xb8\x00\x03\x00\x00", 5);
}
static int erng_attach_cas(int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(ERNG_ATTACH_SITE + 1, e, v, 4);
}
/* With the listener's site, on its page (optional: refused, the attach stays native). */
static int erng_attach_arm(void) {
    if (!erng_page) {
        erng_attach_stage = "page";
        return 0;
    }
    if (!erng_attach_pins() || erng_attach_state() != 0) {
        erng_attach_stage = "pins";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(erng_page, 0x1000, PAGE_READWRITE, &old)) {
        erng_attach_stage = "page";
        return 0;
    }
    erng_write_attach_trampoline(erng_page + ERNG_ATTACH_TRAMPOLINE);
    if (!VirtualProtect(erng_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        erng_attach_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), erng_page, 0x1000);
    if (!erng_attach_cas(erng_attach_rel(X4P(ERNG_DRAW)),
                         erng_attach_rel(erng_page + ERNG_ATTACH_TRAMPOLINE))) {
        erng_attach_stage = "cas";
        return 0;
    }
    erng_attach_done = 1;
    erng_attach_installed = 1;
    erng_attach_stage = "armed";
    return 1;
}
static int erng_attach_owned(void) {
    return !erng_attach_done ||
           (erng_attach_state() == 1 && erng_attach_trampoline_ok(erng_page + ERNG_ATTACH_TRAMPOLINE));
}
static void erng_attach_restore(void) {
    if (erng_attach_done && erng_attach_state() == 1 &&
        erng_attach_cas(erng_attach_rel(erng_page + ERNG_ATTACH_TRAMPOLINE),
                        erng_attach_rel(X4P(ERNG_DRAW)))) {
        erng_attach_done = erng_attach_installed = 0;
    }
}
