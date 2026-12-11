/* Death, part kept in C in both builds: the pointer compare-and-swap of a vtable entry (VirtualProtect around
 * it), as the C makes it (the Rust module calls death_swap_at by its C name, as ship's ship_swap_at). */

/* One vtable slot by compare-and-swap. */
static int death_swap_at(unsigned entry, void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(entry), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)(X4P(entry)), value, expected);
    VirtualProtect(X4P(entry), 8, old, &ignored);
    return actual == expected;
}
