/* Periodic save, kept C part: X4's compresssaves byte, found through the save's own read of it. It stays C
 * while the core has no such Windows call (CORE-REQUESTS.md "session lane, session/periodic_save"). The C
 * module includes this file at its old spot; with the module in Rust periodic_save/c_kept.h includes it and
 * the code reaches the Rust state by its C names. */

static unsigned char *psave_compress_flag(void) {
    if (psave_flag_test) {
        return psave_flag_test;
    }
    static const unsigned char form[4] = {0x44, 0x0f, 0xb6, 0x35};
    if (!image) {
        return NULL;
    }
    const unsigned char *at = X4P(PSAVE_FLAG_READ);
    if (memcmp(at, form, 4)) {
        return NULL;
    }
    int32_t d;
    memcpy(&d, at + 4, 4);
    return (unsigned char *)(at + 8 + d);
}
