/* Travel snapshot, part. Exchange one aligned callback window using the original 128-bit operation. */

static int tsnap_swap16(unsigned site, unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(site), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual = __sync_val_compare_and_swap((unsigned __int128 *)(X4P(site)), expected, value);
    VirtualProtect(X4P(site), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(site), 16);
    return actual == expected;
}
