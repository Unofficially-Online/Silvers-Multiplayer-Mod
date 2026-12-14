/* Swarm seed, part kept in C in both builds: the one-byte interlocked code write (VirtualProtect of the
 * byte, _InterlockedCompareExchange8, the protection back, FlushInstructionCache). The core has no one-byte
 * write way yet (RESHAPE/CORE-REQUESTS.md "swarm_seed"); the Rust module calls it by its C name. */

/* One interlocked byte write. */
static int swseed_swap(unsigned char expected, unsigned char value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(SWSEED_SITE), 1, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    const unsigned char actual = (unsigned char)_InterlockedCompareExchange8(
            (volatile char *)(X4P(SWSEED_SITE)), (char)value, (char)expected);
    VirtualProtect(X4P(SWSEED_SITE), 1, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(SWSEED_SITE), 1);
    return actual == expected;
}
