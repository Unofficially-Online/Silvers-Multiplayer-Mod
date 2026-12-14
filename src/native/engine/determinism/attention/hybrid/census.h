/* Hybrid sectors, part: the census's outside and inside roots. */

/* ---- Census ---- */

/* world_hash_capture_with calls this for every item after hashing it (world_hash_after_item). */
static void hyb_census_item(uint64_t tick, const world_hash_item *item, unsigned char *object) {
    if (!hyb_active) {
        return;
    }
    if (tick != hyb_cen_tick) {
        hyb_cen_tick = tick;
        hyb_cen_outside = hyb_cen_inside = hyb_cen_absent = 0;
        hyb_next_count = 0;
        for (unsigned d = 0; d < 4; d++) {
            lockstep_sha256_init(&hyb_cen_roots[d]);
        }
        lockstep_sha256_init(&hyb_cen_inner);
    }
    unsigned in = 0;
    if (object) {
        in = hyb_inside(object);
    } else {
        const hyb_member *m = hyb_member_find(item->saved);
        if (m) {
            in = m->sector + 1u;
            ++hyb_cen_absent;
        }
    }
    if (in) {
        ++hyb_cen_inside;
        lockstep_sha256_update(&hyb_cen_inner, &item->saved, 8);
        for (unsigned d = 0; d < 4; d++) {
            lockstep_sha256_update(&hyb_cen_inner, item->hash[d], 32);
        }
        if (object) {
            hyb_member_add(item->saved, item->runtime, object, in - 1);
        }
    } else {
        ++hyb_cen_outside;
        for (unsigned d = 0; d < 4; d++) {
            lockstep_sha256_update(&hyb_cen_roots[d], &item->saved, 8);
            lockstep_sha256_update(&hyb_cen_roots[d], item->hash[d], 32);
        }
    }
}
/* gate.hybrid_census(tick), after that tick's capture: the outside state and the summary; the member table
 * is rebuilt from the capture's inside items. 0 before T, without a complete capture of the tick. */
static int hyb_census_text(uint64_t tick) {
    if (!hyb_active || hyb_cen_tick != tick || world_hash_tick != tick || !world_hash_scans) {
        return 0;
    }
    const unsigned total = world_hash_count + world_hash_created_count;
    if (hyb_cen_outside + hyb_cen_inside != total) {
        hyb_fail("census_count");
        return 0;
    }
    char roots[4][65], inner[65];
    unsigned char raw[32];
    for (unsigned d = 0; d < 4; d++) {
        lockstep_sha256_final(&hyb_cen_roots[d], raw);
        hex32(raw, roots[d]);
    }
    lockstep_sha256_final(&hyb_cen_inner, raw);
    hex32(raw, inner);
    const uint64_t entered = hyb_entered, left = hyb_left;
    if (hyb_member_overflow) {
        hyb_fail("members_full");
        return 0;
    }
    hyb_members_swap(1);
    ++hyb_cen_captures;
    hyb_cen_tick = UINT64_MAX; /* a second call for the tick is refused */
    unsigned movers = 0;
    for (unsigned i = 0; i < hyb_member_count; i++) {
        movers += hyb_members[i].mover;
    }
    snprintf(hyb_cen_state, sizeof(hyb_cen_state), "HYBRID_OUTSIDE_1:%llu:%llu:%s:%s:%s:%s",
             (unsigned long long)tick, (unsigned long long)hyb_cen_outside, roots[0], roots[1], roots[2],
             roots[3]);
    snprintf(hyb_cen_summary, sizeof(hyb_cen_summary),
             "tick=%llu outside=%llu inside=%llu absent_inside=%llu members=%u movers=%u "
             "entered=%llu left=%llu inside_root=%s state=%s",
             (unsigned long long)tick, (unsigned long long)hyb_cen_outside,
             (unsigned long long)hyb_cen_inside, (unsigned long long)hyb_cen_absent, hyb_member_count, movers,
             (unsigned long long)(hyb_entered - entered), (unsigned long long)(hyb_left - left), inner,
             hyb_cen_state);
    return 1;
}
