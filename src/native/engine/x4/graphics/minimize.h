/* Check both WM_SIZE paths and the suspension stores before changing the minimized branch. */
#define MINIMIZE_SITE 0x12aed88u
#define MINIMIZE_SUSPEND 0x38f52eeu
static const unsigned char minimize_original[5] = {0xe9, 0x19, 6, 0, 0};
static const unsigned char minimize_joined[5] = {0xe9, 0x27, 6, 0, 0};
static int minimize_pins(void) {
    const unsigned char *size = X4P(0x12aed74u), *pause = X4P(0x12af3a6u), *epilogue = X4P(0x12af3b4u);
    const unsigned char *suspended = X4P(MINIMIZE_SUSPEND);
    int32_t a, b, c, d;
    uint32_t handler;
    /* Both builds have the same instructions. Their data moved relative
     * to the code, so check each RIP-relative operand against its flag. */
    memcpy(&handler, X4P(0x12af40cu), 4);
    memcpy(&a, size + 9, 4);
    memcpy(&b, size + 15, 4);
    memcpy(&c, pause + 2, 4);
    memcpy(&d, pause + 9, 4);
    return X4P(0x12af424u)[WM_SIZE - 2] == 1 && handler == x4_rva(0x12aed74u) &&
           !memcmp(size, "\x48\x83\xff\x01\x75\x13\x40\x88\x3d", 9) && a == (suspended - 2) - (size + 13) &&
           !memcmp(size + 13, "\xc6\x05", 2) && size[19] == 0 && b == (suspended + 1) - (size + 20) &&
           size + 20 == X4P(MINIMIZE_SITE) && !memcmp(size + 20, minimize_original, 5) &&
           size + 25 + 0x619 == pause && size + 25 + 0x627 == epilogue && !memcmp(pause, "\xc6\x05", 2) &&
           pause[6] == 1 && c == (suspended - 3) - (pause + 7) && !memcmp(pause + 7, "\xc6\x05", 2) &&
           pause[13] == 1 && d == suspended - (pause + 14) &&
           !memcmp(epilogue, "\x4c\x8b\xcd\x4c\x8b\xc7\x8b\xd6\x49\x8b\xce", 11);
}

static unsigned char *minimize_site(void) {
    return X4P(MINIMIZE_SITE);
}
