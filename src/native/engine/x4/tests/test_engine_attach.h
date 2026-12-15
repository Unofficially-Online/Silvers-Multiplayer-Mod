/* Verify the attach stub, ownership and restoration separately from the listener. */
static void test_erng_attach_stub(void) {
    unsigned char ta[17];
    erng_write_attach_trampoline(ta);
    assert(ta[0] == 0x4d && ta[1] == 0x8b && ta[2] == 0xc4 && ta[3] == 0xff && ta[4] == 0x25 &&
           *(void **)(ta + 9) == (void *)erng_attach_draw && erng_attach_trampoline_ok(ta));
    ta[0] ^= 1;
    assert(!erng_attach_trampoline_ok(ta));
}
static void test_erng_attach_restore(void) {
    int32_t d;
    DWORD old, ignored;
    char out[256];
    X4P(ERNG_ATTACH_SITE)[0] = 0xe8;
    d = erng_attach_rel(X4P(ERNG_DRAW));
    memcpy(X4P(ERNG_ATTACH_SITE) + 1, &d, 4);
    assert(erng_attach_state() == 0 && !erng_attach_pins());
    assert(VirtualProtect(erng_page, 0x1000, PAGE_READWRITE, &old));
    erng_write_attach_trampoline(erng_page + ERNG_ATTACH_TRAMPOLINE);
    assert(VirtualProtect(erng_page, 0x1000, PAGE_EXECUTE_READ, &ignored));
    assert(erng_attach_cas(erng_attach_rel(X4P(ERNG_DRAW)),
                           erng_attach_rel(erng_page + ERNG_ATTACH_TRAMPOLINE)) &&
           erng_attach_state() == 1);
    erng_attach_done = 1;
    erng_attach_installed = 1;
    assert(erng_attach_owned() && erng_owned());
    X4P(ERNG_ATTACH_SITE + 3)[0] ^= 1;
    assert(erng_attach_state() < 0 && !erng_owned());
    X4P(ERNG_ATTACH_SITE + 3)[0] ^= 1;
    assert(erng_owned());
    assert(erng_status(out, sizeof(out)) > 0 && strstr(out, " attach=1/"));
    erng_restore();
    assert(!erng_installed && erng_restored && !erng_done && erng_state() == 0);
    assert(!erng_attach_installed && !erng_attach_done && erng_attach_state() == 0);
    memset(X4P(ERNG_ATTACH_SITE), 0, 5);
    erng_attach_stage = "off";
}
static void test_erng_attach_image(void) {
    assert(erng_attach_state() == 0 && erng_attach_pins());
    assert(X4REL(ERNG_ATTACH_SITE + 5u, *(int32_t *)(X4P(ERNG_ATTACH_SITE + 1))) == ERNG_DRAW);
    assert(!memcmp(X4P(0xea9102), "\x49\x8b\xcc", 3));
    X4P(0xea90ab)[2] ^= 1;
    assert(!erng_attach_pins());
    X4P(0xea90ab)[2] ^= 1;
    assert(erng_attach_pins());
}
