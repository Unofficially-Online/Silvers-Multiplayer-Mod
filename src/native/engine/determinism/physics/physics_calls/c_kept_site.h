/* Physics calls, kept C part: the check of the code in front of a call and of its import, the two imports'
 * addresses and the pages' fill at arming. One text for the C module's arm (inline there, as it always was)
 * and the Rust arming's phyc_want and phyc_page_write below. */

/* The code in front of the call is X4's, and the call's import holds `want` (Sleep or SetEvent). */
static int phyc_site_ok(unsigned i, void *want) {
    const unsigned char *at = X4P(phyc_sites[i].rva);
    int32_t d;
    void *held = NULL;
    if (memcmp(at - phyc_sites[i].before, phyc_sites[i].bytes, phyc_sites[i].before) || at[0] != 0xff ||
        at[1] != 0x15) {
        return 0;
    }
    memcpy(&d, at + 2, 4);
    return read_local(at + 6 + d, &held, 8) && held && held == want;
}

/* The addresses the two calls' imports must hold: Sleep and SetEvent. */
#define PHYC_WANTS(want)                                                     \
    const HMODULE k = GetModuleHandleW(L"kernel32.dll");                     \
    void *want[PHYC_SITES] = {(void *)(uintptr_t)GetProcAddress(k, "Sleep"), \
                              (void *)(uintptr_t)GetProcAddress(k, "SetEvent")};

/* Our pages (found once), the counters zeroed, SetEvent's address for the signal stub, the stubs; each
 * failure (no pages, no protection change) runs the statements given, then returns 0. */
#define PHYC_PAGE_WRITE(set_event_to, ...)                                \
    if (!phyc_page && !(phyc_page = phyc_alloc())) {                      \
        __VA_ARGS__ return 0;                                             \
    }                                                                     \
    DWORD old;                                                            \
    phyc_live = (phyc_data *)(phyc_page + PHYC_PAGE);                     \
    if (!VirtualProtect(phyc_page, PHYC_PAGE, PAGE_READWRITE, &old)) {    \
        __VA_ARGS__ return 0;                                             \
    }                                                                     \
    memset(phyc_live, 0, sizeof(*phyc_live));                             \
    phyc_live->set_event = set_event_to;                                  \
    phyc_write_stubs(phyc_page);                                          \
    if (!VirtualProtect(phyc_page, PHYC_PAGE, PAGE_EXECUTE_READ, &old)) { \
        __VA_ARGS__ return 0;                                             \
    }                                                                     \
    FlushInstructionCache(GetCurrentProcess(), phyc_page, PHYC_PAGE);

#ifdef X4_RUST_BRIDGE /* the Rust arming's two (their imports are in every bridge build); C: inline */

/* Call i's import's address as the arm wants it: the tests' stand-in, else Sleep or SetEvent. */
static unsigned char *phyc_want(unsigned i) {
    PHYC_WANTS(want)
    return phyc_import_test[i] ? phyc_import_test[i] : want[i];
}

/* Our pages, the counters zeroed, SetEvent's address, the stubs: 1 written, 0 not (no pages). */
static int phyc_page_write(unsigned char *set_event) {
    PHYC_PAGE_WRITE(set_event)
    return 1;
}

#endif
