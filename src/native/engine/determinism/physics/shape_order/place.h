/* Shape order, part: the in-place move. The appended real child goes back to the index of the stand-in it
 * replaced, so the child order is the build order whether or not the file was cached. */

/* The last of count sub-shapes back to index (the entries from index up by one). */
static int sorder_move(unsigned char *compound, uint32_t index, sorder_bounds_fn bounds) {
    uint64_t count = 0;
    unsigned char *subs = NULL, last[SORDER_SUBSHAPE];
    if (!created_read(compound + 0x50, &count, 8) || !created_read(compound + 0x60, &subs, 8) || !subs ||
        !count || count > SORDER_MAX_CHILDREN) {
        return sorder_fail("compound");
    }
    if ((uint64_t)index + 1 >= count) {
        return 1; /* already the last */
    }
    memcpy(last, subs + (count - 1) * SORDER_SUBSHAPE, SORDER_SUBSHAPE);
    memmove(subs + ((size_t)index + 1) * SORDER_SUBSHAPE, subs + (size_t)index * SORDER_SUBSHAPE,
            (size_t)(count - 1 - index) * SORDER_SUBSHAPE);
    memcpy(subs + (size_t)index * SORDER_SUBSHAPE, last, SORDER_SUBSHAPE);
    bounds(compound, index, (uint32_t)(count - index));
    if (sorder_tick != stats.issued) {
        sorder_tick = stats.issued;
        sorder_frame_moves = 0;
    }
    ++sorder_moves;
    ++sorder_frame_moves;
    if (boot_phase != 3) {
        ++sorder_boot_moves;
    }
    LONG64 at = InterlockedIncrement64(&sorder_rows) - 1;
    sorder_ring[(uint64_t)at % SORDER_RING] =
            (sorder_row){stats.issued, (uint32_t)(count - 1), index, (uint32_t)count};
    return 1;
}
/* Testable cores: the native callees as arguments. */
static void sorder_remove_with(sorder_remove_fn original, unsigned char *compound, uint32_t index) {
    original(compound, index);
    if (!sorder_ready()) {
        ++sorder_native;
        return;
    }
    if (sorder_cur.pending) {
        sorder_fail("removal_unpaired");
    }
    sorder_cur.compound = compound;
    sorder_cur.index = index;
    sorder_cur.pending = 1;
    ++sorder_removals;
}
static uint64_t sorder_add_with(sorder_add_fn original, sorder_bounds_fn bounds, unsigned char *compound,
                                void *position, void *rotation, void *shape, uint64_t a5, uint64_t a6) {
    uint64_t result = original(compound, position, rotation, shape, a5, a6);
    if (!sorder_ready()) {
        ++sorder_native;
        sorder_cur.pending = 0;
        return result;
    }
    if (!sorder_cur.pending) {
        ++sorder_appends;
        return result;
    } /* a new child, no stand-in removed: native append */
    sorder_cur.pending = 0;
    if (sorder_cur.compound != compound) {
        sorder_fail("compound_mismatch");
        return result;
    }
    sorder_move(compound, sorder_cur.index, bounds);
    return result;
}
