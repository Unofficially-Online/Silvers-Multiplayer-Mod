/* Conversation owner, part kept in C in both builds: the event vtables' dispatch slots read and swapped
 * (VirtualProtect and a pointer compare-and-swap in X4's vtable; `at` is the image or a test's copy)
 * until the core offers a vtable-slot site (CORE-REQUESTS.md, ui-a block conversation_owner). */

static void **cvo_slot(const unsigned char *at, unsigned i) {
    return (void **)(X4B(at, cvo_events[i].vtable) + 8u * CVO_DISPATCH_SLOT);
}
/* The four vtables as we believe them: type at slot 1, dispatch at slot 2.
 * base is where the image's pointers point: the image itself in the game. */
static int cvo_pins(const unsigned char *at, uintptr_t base) {
    for (unsigned i = 0; i < CVO_EVENTS; i++) {
        uintptr_t slots[3];
        memcpy(slots, X4B(at, cvo_events[i].vtable), sizeof(slots));
        if (slots[1] != X4B(base, cvo_events[i].type) || slots[2] != X4B(base, cvo_events[i].dispatch)) {
            return 0;
        }
    }
    return 1;
}
static int cvo_swap(unsigned char *at, unsigned i, void *expected, void *value) {
    void **p = cvo_slot(at, i);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
