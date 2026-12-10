/* Cutscene ready, kept C part (the C module includes it at cr_swap's spot, rust.h in the Rust build): the
 * 16-bit compare-and-swap of the site's two bytes under a 2-byte protection change and flush. The Rust core
 * has the 16-byte block form (swap_block), not this one (CORE-REQUESTS.md "cutscene_ready"); the Rust calls
 * it by import, the tests by name. */

static int cr_swap(uint16_t expected, uint16_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4B(cr_base, CR_SITE), 2, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint16_t actual = (uint16_t)InterlockedCompareExchange16((volatile SHORT *)(X4B(cr_base, CR_SITE)),
                                                             (SHORT)value, (SHORT)expected);
    VirtualProtect(X4B(cr_base, CR_SITE), 2, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4B(cr_base, CR_SITE), 2);
    return actual == expected;
}
