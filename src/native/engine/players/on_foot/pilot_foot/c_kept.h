/* Pilot foot, part: K3's code patch: the look site's word by compare-and-swap. It stays C while the core has
 * no compare-and-swap of an X4 code word (core B4b's cas_block); with the module in Rust the generated rust.h
 * includes it, and the Rust calls it by these names. */

/* The word in the running build: the mov's displacement to the same input pointer; the jmp's rel8 stays,
 * as site and target move together. */
static inline uint64_t pfoot_look_word(uint64_t word) {
    int32_t d;
    memcpy(&d, (unsigned char *)&word + 3, 4);
    d = X4D((uint32_t)(PFOOT_LOOK_SITE + 7u + (uint32_t)d), PFOOT_LOOK_SITE + 7u);
    memcpy((unsigned char *)&word + 3, &d, 4);
    return word;
}
static unsigned char *pfoot_look_site; /* the image's site, a test's; NULL: no patch (tests without one) */
static int pfoot_look_patched;
static volatile LONG64 pfoot_look_held;
/* A scripted mouse look of this client (pstk_local_drain) stands for a person's device. */
static int pfoot_look_scripted;
/* The site's 8-byte word by compare-and-swap. */
static int pfoot_look_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!pfoot_look_site || !VirtualProtect(pfoot_look_site, 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)pfoot_look_site,
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(pfoot_look_site, 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), pfoot_look_site, 8);
    return actual == expected;
}
static int pfoot_look_install(void) {
    if (!pfoot_look_site || pfoot_look_patched) {
        return 1;
    }
    if (!pfoot_look_swap(PFOOT_LOOK_ORIGINAL, PFOOT_LOOK_PATCHED)) {
        return 0;
    }
    pfoot_look_patched = 1;
    return 1;
}
static int pfoot_look_uninstall(void) {
    if (pfoot_look_patched && pfoot_look_swap(PFOOT_LOOK_PATCHED, PFOOT_LOOK_ORIGINAL)) {
        pfoot_look_patched = 0;
    }
    return !pfoot_look_patched;
}
static int pfoot_look_intact(void) {
    uint64_t now = 0;
    return !pfoot_look_site ||
           (pfoot_look_patched && read_local(pfoot_look_site, &now, 8) && now == PFOOT_LOOK_PATCHED);
}
