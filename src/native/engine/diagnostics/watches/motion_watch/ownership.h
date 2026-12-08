/* Motion watch, part: the hooks' ownership and restore, and the MOTION_ORDER and MOTION_TARGET row text.
 * They come after the doors and splines: the ownership check and the restore cover the doors' hooks too. */

/* Every hook installed is still ours (the gate's ownership list). */
static int motion_order_owned(void) {
    for (unsigned i = 0; i < MOTION_ORDER_SITES; i++) {
        if (motion_order_done[i] && motion_order_state(i) != 1) {
            return 0;
        }
    }
    for (unsigned i = 0; i < MOTION_REFRESH_SITES; i++) {
        if (motion_refresh_done[i] && motion_refresh_state(i) != 1) {
            return 0;
        }
    }
    return motion_target_owned() && motion_event_owned() && motion_door_owned();
}
/* At the stop: every hook back to X4's bytes. */
static void motion_order_restore(void) {
    motion_door_restore();
    for (unsigned i = 0; i < MOTION_ORDER_SITES; i++) {
        if (motion_order_done[i] && motion_order_state(i) == 1 &&
            motion_order_cas(motion_order_sites[i],
                             motion_order_rel(motion_order_sites[i], motion_order_stubs + 0x20u * i),
                             motion_order_rel(motion_order_sites[i], X4P(MOTION_ORDER_QUEUE)))) {
            motion_order_done[i] = 0;
        }
    }
    for (unsigned i = 0; i < MOTION_TARGET_ENTRIES; i++) {
        if ((motion_target_swapped & (1u << i)) &&
            motion_target_swap(i, (void *)motion_target_set, X4P(MOTION_TARGET_SET))) {
            motion_target_swapped &= ~(1u << i);
        }
    }
    for (unsigned i = 0; i < MOTION_EVENT_KINDS; i++) {
        if ((motion_event_swapped & (1u << i)) &&
            motion_event_swap(i, motion_event_forwarder(i), X4P(motion_event_kinds[i].dispatch))) {
            motion_event_swapped &= ~(1u << i);
        }
    }
    for (unsigned i = 0; i < MOTION_REFRESH_SITES; i++) {
        if (motion_refresh_done[i] && motion_refresh_state(i) == 1 &&
            motion_order_cas(motion_refresh_sites[i],
                             motion_order_rel(motion_refresh_sites[i], motion_refresh_stub(i)),
                             motion_order_rel(motion_refresh_sites[i], X4P(MOTION_REFRESH_FN)))) {
            motion_refresh_done[i] = 0;
        }
    }
    int any = motion_target_swapped != 0 || motion_event_swapped != 0;
    for (unsigned i = 0; i < MOTION_ORDER_SITES; i++) {
        any |= motion_order_done[i];
    }
    for (unsigned i = 0; i < MOTION_REFRESH_SITES; i++) {
        any |= motion_refresh_done[i];
    }
    if (!any) {
        motion_order_installed = 0;
    }
}
static int motion_order_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_order_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!motion_order_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_ORDER_RING && index < (uint64_t)(count - (LONG64)MOTION_ORDER_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const motion_order_row_t *r = &motion_order_ring[index % MOTION_ORDER_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index + 1) {
        return 0; /* still being written */
    }
    char point[0xa1], ref[48];
    motion_watch_hex(point, r->point, 0x50);
    motion_ref_text(ref, r->ref);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "saved", r->saved);
    status_hex_digits(&row, "site", r->site, 8);
    status_key(&row, "chain");
    status_append_hex_digits(&row, r->chain[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[1], 8);
    status_key(&row, "ref");
    status_append_text(&row, ref);
    status_append_text(&row, "/");
    status_append_uint(&row, r->connection);
    status_text(&row, "point", point);
    return status_end(&row);
}
static int motion_target_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&motion_target_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!motion_target_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MOTION_TARGET_RING && index < (uint64_t)(count - (LONG64)MOTION_TARGET_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const motion_target_row_t *r = &motion_target_ring[index % MOTION_TARGET_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index + 1) {
        return 0; /* still being written */
    }
    char transform[0x81], ref[48];
    motion_watch_hex(transform, r->transform, 0x40);
    motion_ref_text(ref, r->ref);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "saved", r->saved);
    status_hex_digits(&row, "model", r->model_vt, 8);
    status_hex(&row, "flag", r->flag);
    status_key(&row, "chain");
    status_append_hex_digits(&row, r->chain[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[1], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[2], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[3], 8);
    status_text(&row, "ref", ref);
    status_text(&row, "transform", transform);
    return status_end(&row);
}
