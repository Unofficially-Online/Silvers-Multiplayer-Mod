/* MD media, kept C part: the action's vtable slot swap (VirtualProtect + compare-and-swap on X4's slot).
 * C in both builds until the core offers it (RESHAPE CORE-REQUESTS.md, lane ui-b, md_media). */

/* The action's vtable slot from expected to value by compare-and-swap; 1 when it held expected. */
static int mdv_slot_swap(void *expected, void *value) {
    void **slot = (void **)(X4B(mdv_base, MDV_ACTION_VTABLE) + MDV_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((PVOID volatile *)slot, value, expected);
    VirtualProtect(slot, 8, old, &ignored);
    return actual == expected;
}
