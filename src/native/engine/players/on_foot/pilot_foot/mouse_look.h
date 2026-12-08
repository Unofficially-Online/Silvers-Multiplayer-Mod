/* Pilot foot, part: K3: mouse look without this process's device state. */

/* ---- K3: mouse look without this process's device state ---- */

/* X4's look step adds the bank's mouse look only when four values of this process allow it. With the module
 * live those tests are jumped over, so a replayed look turns the walker on every PC alike. The walker's own
 * client records a look value only while its own four values allow it. */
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
/* This process's four values as d7f2ed..d7f33e reads them: 1 = X4 would take a mouse look value now. */
static int pfoot_look_device(void) {
    unsigned char *input = pfoot_input(), *device = NULL, *flag_at = NULL, *holder = NULL, *inner = NULL;
    unsigned char on = 0, flag = 0, held = 0;
    void **vtable = NULL;
    volatile int ok = 0;
    if (!input || !read_local(input + 0x9053, &on, 1) || !on) {
        return 0;
    }
    if (!read_local(input + 0x64a0, &device, 8) || !device || !read_local(device, &vtable, 8) || !vtable) {
        return 0;
    }
    __try {
        ok = ((unsigned char (*)(void *))vtable[0x50 / 8])(device) != 0;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        ok = 0;
    }
    if (!ok) {
        return 0;
    }
    if (!read_local(X4B(pnat_base, 0x6cf1578u), &flag_at, 8) || !flag_at || !read_local(flag_at, &flag, 1) ||
        !flag) {
        return 0;
    }
    if (!read_local(X4B(pnat_base, 0x6cf1568u), &holder, 8) || !holder) {
        return 0;
    }
    if (read_local(holder + 8, &inner, 8) && inner && (!read_local(inner + 0x197, &held, 1) || held)) {
        return 0;
    }
    return 1;
}
/* The capture of a look value on the walker's own client: 0 = this client's device would not take it. */
static int pfoot_look_record(void) {
    if (!pfoot_look_patched || pfoot_look_scripted || pfoot_look_device()) {
        return 1;
    }
    InterlockedIncrement64(&pfoot_look_held);
    return 0;
}
