/* HUD weapons, kept C part 1: the page's two trampolines and a call's bytes (the kept install writes them;
 * the tests read them). It stays C until the core offers near-page code (RESHAPE CORE-REQUESTS.md, lane
 * ui-b, hud_weapons); the C module includes it at this spot, the Rust module's shell at its end. */

/* The page: two trampolines, jmp [rip]; abs64 (hudw_primary at +0, hudw_secondary at +0x20). */
static void hudw_write_trampolines(unsigned char *p) {
    static const unsigned char jmp[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *t[2] = {(void *)hudw_primary, (void *)hudw_secondary};
    for (unsigned i = 0; i < 2; i++) {
        memcpy(p + i * 0x20u, jmp, 6);
        memcpy(p + i * 0x20u + 6, &t[i], 8);
    }
}
static unsigned char *hudw_trampoline(unsigned target) {
    return hudw_page + (target == HUDW_SECONDARY ? 0x20u : 0u);
}
static void hudw_call(unsigned rva, const unsigned char *to, unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)to - (intptr_t)(X4P(rva) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
}
