/* Find order, kept C part (included by find_order.h in the C build and by rust.h in the Rust build): the
 * rel32 swap at a call site, a 4-byte locked CAS on X4 code (the Rust core has only the 8-byte one; RESHAPE
 * CORE-REQUESTS: find_order). The Rust arm and restore call it by its C name. */

/* The rel32 at site+1 sits inside one 64-byte line: one locked CAS. */
static int find_order_site_swap(unsigned site, int32_t expected, int32_t value) {
    unsigned char *rel = X4P(site) + 1;
    DWORD old, ignored;
    if (((uintptr_t)rel & 63) > 60 || !VirtualProtect(rel, 4, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    int32_t actual = (int32_t)InterlockedCompareExchange((volatile LONG *)rel, (LONG)value, (LONG)expected);
    VirtualProtect(rel, 4, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(site), 5);
    return actual == expected;
}
static int find_order_swap(int32_t expected, int32_t value) {
    return find_order_site_swap(FIND_ORDER_SITE, expected, value);
}
static int find_order_space_swap(int32_t expected, int32_t value) {
    return find_order_site_swap(FIND_ORDER_SPACE_SITE, expected, value);
}
