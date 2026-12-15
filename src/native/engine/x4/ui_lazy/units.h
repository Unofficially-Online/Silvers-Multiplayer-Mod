/* Unit storage capacity. A dirty or unreadable cache needs the native calculation.
 * No 32-bit capacity can equal UINT64_MAX, including a clean zero. */
#ifndef X4MP_RUST_UI_LAZY
static uint64_t ul_units_cached(const void *container) {
    const unsigned char *c = container;
    unsigned char dirty;
    uint32_t cached;
    if (read_local(c + X4_OFF_DEFENSIBLE_UNITS_PENDING, &dirty, 1) && !dirty &&
        read_local(c + X4_OFF_DEFENSIBLE_UNIT_TOTAL, &cached, 4)) {
        return cached;
    }
    return UINT64_MAX;
}
#endif

/* X4 writes its cache only with no exclusion and a zero flag byte. The address is compared,
 * never dereferenced. It cannot equal a storage module on the ship. */
static void *ul_units_none(void) {
    static unsigned char unused[16];
    return unused;
}

static uint64_t ul_units_peek(void *container, void *filter, uint64_t flag) {
    if (!filter && !(flag & 0xff)) {
        uint64_t cached = ul_units_cached(container);
        if (cached != UINT64_MAX) {
            return cached;
        }
        filter = ul_units_none();
    }
    return ((ul_units_fn)(void *)ul_trampoline(UL_UNITS))(container, filter, flag);
}
