/* Both builds pin the site, pause target and all three stores before changing the player's blur block. */
static int hown_blur_image_ok(const unsigned char *base) {
    int32_t rel;
    if (memcmp(X4B(base, HOWN_BLUR_SITE), hown_blur_head, sizeof(hown_blur_head)) ||
        ((HOWN_BLUR_SITE + HOWN_BLUR_SITE_SIZE - 1u) & ~15u) != (HOWN_BLUR_SITE & ~15u)) {
        hown_blur_why = "site";
        return 0;
    }
    if (memcmp(X4B(base, 0x711442u), "\x4c\x8b\xf9", 3)) {
        hown_blur_why = "r15";
        return 0;
    }   /* mov r15,rcx: the Move's player */
    /* the pause's jump (jne rel32 at 0x711484) goes to the block's end, which holds movaps xmm6,xmm9 */
    memcpy(&rel, X4B(base, 0x711486u), 4);
    if (memcmp(X4B(base, 0x711482u), "\x84\xc0\x0f\x85", 4) || X4REL(0x71148au, rel) != HOWN_BLUR_PAST ||
        memcmp(X4B(base, HOWN_BLUR_PAST), "\x41\x0f\x28\xf1", 4)) {
        hown_blur_why = "past";
        return 0;
    }
    /* the three stores: movss [blur],xmm0 at 0x7115d0 and 0x71177b, mov dword [blur],0 at 0x711785 */
    static const struct {
        unsigned at, disp, end;
        const char *bytes;
        unsigned length;
    } stores[3] = {{0x7115d0u, 4u, 0x7115d8u, "\xf3\x0f\x11\x05", 4},
                   {0x71177bu, 4u, 0x711783u, "\xf3\x0f\x11\x05", 4},
                   {0x711785u, 2u, 0x71178fu, "\xc7\x05", 2}};
    for (unsigned i = 0; i < 3; i++) {
        memcpy(&rel, X4B(base, stores[i].at + stores[i].disp), 4);
        if (memcmp(X4B(base, stores[i].at), stores[i].bytes, stores[i].length) ||
            X4REL(stores[i].end, rel) != HOWN_BLUR_GLOBAL) {
            hown_blur_why = "stores";
            return 0;
        }
    }
    if (memcmp(X4B(base, 0x711785u + 6u), "\x00\x00\x00\x00", 4)) {
        hown_blur_why = "stores";
        return 0;
    }
    return 1;
}
