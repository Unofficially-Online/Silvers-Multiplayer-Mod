/* Periodic save, kept C part: X4's compresssaves byte, found through the save's own read of it. The C
 * module's only (it includes this file at its old spot); with the module in Rust the byte is found by
 * rust/engine/session/periodic_save/flag_read.rs (fact game_class SAVE_COMPRESS_FLAG_READ_SITE). */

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
