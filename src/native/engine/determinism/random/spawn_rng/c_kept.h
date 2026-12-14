/* Spawn RNG, part kept in C in both builds (Windows): the pins of Generate and the two functions it reaches,
 * the 8-byte interlocked swap of Generate's entry word (VirtualProtect around it), and the creation trace's
 * started flag (a variable of diagnostics/traces/creation_trace, declared here first as in the unit). The
 * core has no entry-word swap with a jump to a thunk slot yet (RESHAPE/CORE-REQUESTS.md "spawn_rng"); the
 * Rust module calls these by their C names. */

static int spawn_rng_pins(void) {
    static const unsigned char entry[8] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74};
    return hash_ok(X4P(SPAWN_RNG_ENTRY), 1090,
                   "ed86616b763698739cd1635d6de0e430f804971eb10f63e9c1ae78e856b7cb5e") &&
           hash_ok(X4P(0xc82060), 3073, "fbfd2881e3e95f5225c74c2646046cf2ca3b7f27f9c9f3f77fb3e37becdf78ba") &&
           hash_ok(X4P(0x50e4a0), 4119, "bb77fd0b832098a6478588b40f756ee84ab6c6a9af321826c742900ae428761c") &&
           !memcmp(X4P(SPAWN_RNG_ENTRY), entry, sizeof(entry));
}
static int spawn_rng_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(SPAWN_RNG_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(SPAWN_RNG_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(SPAWN_RNG_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(SPAWN_RNG_ENTRY), 8);
    return actual == expected;
}
/* diagnostics/traces/creation_trace.h: the other owner of this entry */
static volatile LONG creation_started;
