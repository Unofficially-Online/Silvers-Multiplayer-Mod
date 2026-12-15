/* View scenes, part: the scenes' anchors, A's pin, the frame and the latch hooks. */

/* ---- Anchors ---- */

/* The native anchor call for one held scene, when its view point's zone is not the anchor any more. */
static void vsc_anchor(vsc_entry_t *e) {
    unsigned char *scene = e->scene, *zone = rc_ancestor(e->point, 0x6d);
    if (!scene || !zone) {
        return;
    }
    unsigned char *now = *(unsigned char *volatile *)(scene + 0x40);
    if (now == zone) {
        return;
    }
    const unsigned char rebase = now && rc_ancestor(now, 0xf) == rc_ancestor(zone, 0xf);
    /* As 0x97e4xx holds the zone across the call; the scene takes its own reference, so this one is never the
     * last. */
    volatile LONG *state = VSC_ZONE_STATE_WORD(zone), *count = VSC_ZONE_COUNT_WORD(zone);
    InterlockedCompareExchange(state, 2, 1);
    InterlockedIncrement(count);
    void *held = zone;
    (vsc_anchor_native ? vsc_anchor_native : (vsc_anchor_fn)(void *)(X4P(VSC_ANCHOR)))(scene, &held, rebase);
    if (!InterlockedDecrement(count)) {
        rc_fail("scene_anchor_ref");
    }
    ++vsc_moves;
    vsc_rebases += rebase;
}
/* A is about to go to the sector `next` (another sector than its anchor's): when another latched view point
 * is still in the anchor's sector, whose bodies are in A (the table does not hold that sector), A is pinned
 * to it instead (1). */
static int vsc_a_pin_from(void *scene, void *next) {
    unsigned char *const now = *(unsigned char *volatile *)((unsigned char *)scene + 0x40);
    void *const was = now ? rc_ancestor(now, 0x58) : NULL;
    int tabled = 0;
    for (unsigned k = 0; was && k < VSC_ENTRIES; k++) {
        tabled |= vsc_entries[k].sector == was;
    }
    for (unsigned i = 1; was && next && was != next && !tabled && i < view_count && i < VIEW_MAX; i++) {
        if (!vsc_read_ok(x4_component_pointer(view_points[i]), view_ids[i]) ||
            rc_ancestor(x4_component_pointer(view_points[i]), 0x58) != was) {
            continue;
        }
        vsc_a.point = x4_component_pointer(view_points[i]);
        vsc_a.view = i;
        vsc_a.released = 0;
        MemoryBarrier();
        vsc_a.sector = was;
        ++vsc_pins;
        return 1;
    }
    return 0;
}
static int vsc_a_pin(void *scene, void *zone) {
    return vsc_a_pin_from(scene, zone ? rc_ancestor(zone, 0x58) : NULL);
}
/* The anchors of every held scene, pinned A's too; with 'latch' A at view point 1's zone while it is not
 * pinned (and pinned instead, by X4's camera call's rule, when view point 1 leaves a sector another view
 * point stays in). */
static void vsc_anchors(void) {
    for (unsigned k = 0; k < VSC_ENTRIES; k++) {
        if (vsc_entries[k].sector && vsc_entries[k].point) {
            vsc_anchor(&vsc_entries[k]);
        }
    }
    if (!vsc_a.sector && vsc_anchor_latch && vsc_a.scene && view_count &&
        vsc_read_ok(x4_component_pointer(view_points[0]), view_ids[0])) {
        unsigned char *const zone = rc_ancestor(x4_component_pointer(view_points[0]), 0x6d);
        if (zone && !vsc_a_pin(vsc_a.scene, zone)) {
            vsc_entry_t home;
            memset(&home, 0, sizeof(home));
            home.scene = vsc_a.scene;
            home.point = x4_component_pointer(view_points[0]);
            const uint64_t moves = vsc_moves;
            vsc_anchor(&home);
            vsc_anchor_home += vsc_moves - moves;
        }
    }
    if (vsc_a.sector && vsc_a.point) {
        vsc_anchor(&vsc_a);
    }
}
/* rc_frame, after view point 1 is latched. */
static int vsc_frame(uint64_t tick) {
    if (!vsc_created) {
        if (!vsc_create()) {
            return 0;
        }
        InterlockedExchange(&vsc_active, 1);
    }
    vsc_latch(tick);
    vsc_anchors();
    return 1;
}
/* The view points' latch holds its refresh while the zone slot is not ours (view_refresh_hold): the group
 * goes in at the gate's join point after the first admitted frame, and that frame's latch came first. A hot
 * joiner latches without a refresh and installs the group at its admission (session/join/join_passes.h). */
static int vsc_refresh_hold(void) {
    return vsc_armed && !vsc_installed && !join_tick_base();
}
/* The view points' latch, before its attention refresh: the table and the anchors for the view points it just
 * latched. Not before the scenes exist (the first frame's creation stays vsc_frame's) and not without view
 * point 1, whose sector is A's. */
static void vsc_before_refresh(uint64_t tick) {
    uint64_t id = 0;
    if (!vsc_armed || !vsc_created || !InterlockedCompareExchange(&vsc_active, 0, 0) || !view_count ||
        !x4_component_pointer(view_points[0]) ||
        !read_local((unsigned char *)x4_component_pointer(view_points[0]) + 8, &id, 8) || id != view_ids[0]) {
        return;
    }
    vsc_latch_home(tick, rc_ancestor(x4_component_pointer(view_points[0]), 0x58));
    vsc_anchors();
    ++vsc_pre;
}
/* Only a shared view point can move a managed scene in latch mode. Native mode retains A's pin. */
static void vsc_anchor_call(void *scene, void **zone, unsigned char rebase) {
    const vsc_anchor_fn native =
            vsc_anchor_native ? vsc_anchor_native : (vsc_anchor_fn)(void *)(X4P(VSC_ANCHOR));
    InterlockedIncrement64(&rc_stub_calls[RC_VIEW_ANCHOR_CALL]);
    if (InterlockedCompareExchange(&vsc_active, 0, 0) && scene && zone) {
        if (scene == vsc_a.scene && *zone) {
            if (vsc_a.sector) {
                ++vsc_anchor_skips;
                return;
            }
            if (vsc_anchor_latch) {
                ++vsc_anchor_camera;
                return;
            }
            if (vsc_a_pin(scene, *zone)) {
                ++vsc_anchor_skips;
                return;
            }
        } else if (vsc_anchor_latch) {
            /* Released scenes can still contain bodies during the grace period. */
            for (unsigned k = 0; k < VSC_ENTRIES; k++) {
                if (scene == vsc_entries[k].scene && *zone) {
                    ++vsc_table_camera;
                    vsc_table_camera_tick = stats.issued;
                    return;
                }
            }
        }
    }
    native(scene, zone, rebase);
}
