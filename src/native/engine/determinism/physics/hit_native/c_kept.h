/* Hit native, part: publish the split page only after a successful instruction-cache flush. */

/* A page within reach of the call's 32-bit displacement. */
static unsigned char *hitn_page_near(unsigned char *site) {
    uintptr_t at = (uintptr_t)site & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, HITN_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t rel = (intptr_t)p - (intptr_t)(site + 5);
            if (rel >= INT32_MIN && rel <= INT32_MAX) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int hitn_install(void) {
    if (hitn_installed) {
        return 1;
    }
    unsigned char now[16];
    if (!read_local(X4P(HITN_BLOCK), now, 16) || memcmp(now, hitn_block_original, 16)) {
        hitn_stage = "block";
        return 0;
    }
    if (!hitn_page && !(hitn_page = hitn_page_near(X4P(HITN_SITE)))) {
        hitn_stage = "page";
        return 0;
    }
    unsigned char stub[13];
    void *handler = (void *)hitn_cast;
    DWORD old;
    if (!hitn_stub(hitn_page, hitn_page + 0x1000, stub)) {
        hitn_stage = "stub";
        return 0;
    }
    memcpy(hitn_page, stub, 13);
    memset(hitn_page + 0x1000, 0, 8);
    memcpy(hitn_page + 0x1008, &handler, 8);
    if (!VirtualProtect(hitn_page, 0x1000, PAGE_EXECUTE_READ, &old) ||
        !FlushInstructionCache(GetCurrentProcess(), hitn_page, 0x1000)) {
        hitn_stage = "protect";
        return 0;
    }
    int32_t rel = (int32_t)((intptr_t)hitn_page - (intptr_t)(X4P(HITN_SITE) + 5));
    memcpy(hitn_block_patched, hitn_block_original, 16);
    memcpy(hitn_block_patched + 2, &rel, 4);
    if (!hitn_swap(hitn_block_original, hitn_block_patched)) {
        hitn_stage = "cas";
        return 0;
    }
    hitn_installed = 1;
    hitn_restored = 0;
    return 1;
}
