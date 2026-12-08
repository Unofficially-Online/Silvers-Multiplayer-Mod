/* View scenes, part: slot 943's answer: the table, pinned A, lazy scenes. */

/* ---- Slot 943's answer ---- */

/* A is pinned elsewhere and X4 answers A for this sector (the universe player's): a table scene now, if a
 * latched view point is in the sector and a scene is free. Not in a client's own presentation scope: what a
 * client asks for its own display must not change the table. */
static void *vsc_lazy_scene(void *sector) {
    if (InterlockedCompareExchange(&pres_open, 0, 0)) {
        return NULL;
    }
    for (unsigned i = 0; i < view_count && i < VIEW_MAX; i++) {
        if (!vsc_read_ok(x4_component_pointer(view_points[i]), view_ids[i]) ||
            rc_ancestor(x4_component_pointer(view_points[i]), 0x58) != sector) {
            continue;
        }
        for (unsigned k = 0; k < VSC_ENTRIES; k++) {
            vsc_entry_t *const e = &vsc_entries[k];
            if (!vsc_free(e, stats.issued)) {
                continue;
            }
            e->point = x4_component_pointer(view_points[i]);
            e->view = i;
            e->released = 0;
            MemoryBarrier();
            e->sector = sector;
            ++vsc_lazy;
            ++vsc_assigns;
            vsc_anchor(e);
            return e->scene;
        }
        return NULL;
    }
    return NULL;
}
/* 'latch', A not pinned, X4 answers A for `sector`: when that is view point 1's sector now and A's anchor is
 * still in the sector it came from, where another view point stays, A is pinned there (the question of view
 * point 1's ship at its re-parent, before the latch). Not in a client's own presentation scope. */
static int vsc_a_pin_ask(void *sector) {
    if (!vsc_anchor_latch || vsc_a.sector || !vsc_a.scene || !sector ||
        InterlockedCompareExchange(&pres_open, 0, 0) || !view_count ||
        !vsc_read_ok(x4_component_pointer(view_points[0]), view_ids[0]) ||
        rc_ancestor(x4_component_pointer(view_points[0]), 0x58) != sector) {
        return 0;
    }
    if (vsc_a_pin_from(vsc_a.scene, sector)) {
        ++vsc_pins_ask;
        return 1;
    }
    /* Nobody stays where A is anchored: A goes to view point 1's new zone now, before the body this question
     * is for is made, as X4's camera call did in 'native'. At the latch that body would be in the old
     * anchor's frame, which a move into another cluster does not rebase. */
    unsigned char *const now = *(unsigned char *volatile *)((unsigned char *)vsc_a.scene + 0x40);
    if (now && rc_ancestor(now, 0x58) != sector) {
        vsc_entry_t home;
        memset(&home, 0, sizeof(home));
        home.scene = vsc_a.scene;
        home.point = x4_component_pointer(view_points[0]);
        const uint64_t moves = vsc_moves;
        vsc_anchor(&home);
        vsc_anchor_ask += vsc_moves - moves;
    }
    return 0;
}
/* X4's answer for a zone of `sector` as it would be outside the slot scope it was asked in; outside one: as
 * it is. */
static void *vsc_unscoped(void *zone, void *sector, void *scene) {
    if (pstk_scope_slot < 2 || !sector || !vsc_a.scene || !view_count ||
        !vsc_read_ok(x4_component_pointer(view_points[0]), view_ids[0])) {
        return scene;
    }
    if (rc_ancestor(x4_component_pointer(view_points[0]), 0x58) == sector) {
        if (scene != vsc_a.scene) {
            ++vsc_scoped_home;
            vsc_ask_note(zone, sector, scene, 1);
        }
        return vsc_a.scene;
    }
    if (scene == vsc_a.scene) {
        ++vsc_scoped_other;
        vsc_ask_note(zone, sector, scene, 0);
        return NULL;
    }
    return scene;
}
/* Slot 943: the table, pinned A, then the native answer; a native B the table does not hold is no scene, and
 * a native A while A is pinned to another sector is a table scene made now, or none. */
static void *vsc_answer(void *zone, vsc_zone_fn native) {
    if (!InterlockedCompareExchange(&vsc_active, 0, 0)) {
        return native(zone);
    }
    void *sector = rc_ancestor(zone, 0x58);
    for (unsigned k = 0; sector && k < VSC_ENTRIES; k++) {
        if (vsc_entries[k].sector == sector) {
            return vsc_entries[k].scene;
        }
    }
    void *const pinned = vsc_a.sector;
    if (sector && pinned == sector) {
        return vsc_a.scene;
    }
    void *scene = vsc_unscoped(zone, sector, native(zone));
    /* No scene from X4, or its B, for a sector the table does not hold yet: a table scene now when a view
     * point is in it (a view point's re-parent raises its new zone's chain before the latch), else none. */
    if (!scene || scene == vsc_entries[0].scene) {
        void *const made = sector ? vsc_lazy_scene(sector) : NULL;
        if (made) {
            if (scene) {
                ++vsc_lazy_b;
            } else {
                ++vsc_lazy_none;
            }
        }
        return made;
    }
    if (scene && !pinned && scene == vsc_a.scene && vsc_a_pin_ask(sector)) {
        return vsc_lazy_scene(sector);
    }
    if (scene && pinned && scene == vsc_a.scene) {
        return sector ? vsc_lazy_scene(sector) : NULL;
    }
    return scene;
}
/* The scene slot 943 answers for a zone, without changing the table (no pin, no lazy scene): the table,
 * pinned A, X4's own A or nothing (vsc_fpc_rescene). */
static void *vsc_scene_of(void *zone) {
    void *const sector = zone ? rc_ancestor(zone, 0x58) : NULL;
    if (!sector) {
        return NULL;
    }
    for (unsigned k = 0; k < VSC_ENTRIES; k++) {
        if (vsc_entries[k].sector == sector) {
            return vsc_entries[k].scene;
        }
    }
    if (vsc_a.sector) {
        return vsc_a.sector == sector ? vsc_a.scene : NULL;
    }
    void *const scene = vsc_unscoped(
            zone, sector, (vsc_zone_native ? vsc_zone_native : (vsc_zone_fn)(void *)(X4P(VSC_ZONE)))(zone));
    return scene && scene == vsc_a.scene ? scene : NULL;
}
/* The two slot-943 entries X4 calls. */
static void *vsc_zone_scene(void *zone) {
    return vsc_answer(zone, vsc_zone_native ? vsc_zone_native : (vsc_zone_fn)(void *)(X4P(VSC_ZONE)));
}
static void *vsc_highway_scene(void *zone) {
    return vsc_answer(zone,
                      vsc_highway_native ? vsc_highway_native : (vsc_zone_fn)(void *)(X4P(VSC_HIGHWAY)));
}
