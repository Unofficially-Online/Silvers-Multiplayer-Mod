/* Nav octrees, part: lookup and invalidation rows. */

/* ---- Lookup and invalidation rows ---- */

/* The site of a return address: 0..3 the lookups, 4..7 the invalidations, 8 the tail jump, 9 other. */
static unsigned noct_site_of(const void *ret, int invalidation) {
    uintptr_t at = (uintptr_t)(X4R((const unsigned char *)ret));
    for (unsigned i = invalidation ? 4 : 0; i < (invalidation ? 8u : 4u); i++) {
        if (at == noct_look_returns[i]) {
            return i;
        }
    }
    return invalidation ? 8u : 9u;
}
/* Under the lock: one row per (site, object, flag, ask, result) and frame, counted. */
static void noct_look_note(uint64_t id, unsigned site, unsigned flag, unsigned ask, unsigned result) {
    for (unsigned i = 0; i < noct_look_frame_count; i++) {
        noct_look *l = &noct_look_frame[i];
        if (l->id == id && l->site == site && l->flag == flag && l->ask == ask && l->result == result) {
            ++l->count;
            return;
        }
    }
    if (noct_look_frame_count >= NOCT_LOOK_FRAME) {
        ++noct_look_overflow;
        return;
    }
    noct_look_frame[noct_look_frame_count++] =
            (noct_look){0, id, 1, (uint8_t)site, (uint8_t)flag, (uint8_t)ask, (uint8_t)result};
}
/* Join: the frame's rows into the ring with the frame's tick. Under the lock. */
static void noct_look_flush(uint64_t tick) {
    for (unsigned i = 0; i < noct_look_frame_count; i++) {
        noct_look l = noct_look_frame[i];
        l.tick = tick;
        LONG64 at = InterlockedIncrement64(&noct_looks) - 1;
        noct_look_ring[(uint64_t)at % NOCT_LOOK_RING] = l;
    }
    noct_look_frame_count = 0;
}
