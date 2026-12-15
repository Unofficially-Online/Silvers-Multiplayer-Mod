/* Model a seated player with a final reference and one with an extra holder. */
static struct {
    void *self;
    int calls;
} pdrop_seen;
static void test_pdrop_last_release(void *self) {
    pdrop_seen.self = self;
    ++pdrop_seen.calls;
}
static void test_pdrop_pair(unsigned char *a, unsigned char *b) {
    static void *vtable[1] = {(void *)test_pdrop_last_release};

    memset(a, 0, 0x400);
    memset(b, 0, 0x400);
    void **va = (void **)(a + 0x38), **vb = (void **)(b + 0x38);
    *va = vtable;
    *vb = vtable;
    *(LONG *)(a + 0x40) = 1;
    *(LONG *)(a + 0x44) = 2;
    *(LONG *)(b + 0x40) = 2;
    *(LONG *)(b + 0x44) = 2;
    void *seat_vector[3] = {(void *)0x1111, (void *)0x2222, (void *)0x2222};
    unsigned char *parent = (unsigned char *)0x7fff0000ull;
    memcpy(a + 0x70, &parent, 8);
    memcpy(a + 0x308, seat_vector, sizeof(seat_vector));
}
static void test_pdrop_restored(unsigned char *a, void *const own_vector[3]) {
    assert(*(LONG *)(a + 0x40) == 0 && *(LONG *)(a + 0x44) == 3 && !*(void **)(a + 0x70) &&
           !memcmp(a + 0x308, own_vector, 3 * sizeof(*own_vector)));
}
