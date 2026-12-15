/* View scenes, part: the table of scenes, kept at every latch. */

/* ---- The table of scenes ---- */

static void vsc_view_forget(void) {
    for (unsigned i = 0; i < VIEW_MAX; i++) {
        vsc_view_entry[i] = -1;
        vsc_view_id[i] = 0;
    }
}
static unsigned vsc_blocked_now;
static int vsc_read_ok(void *p, uint64_t id) {
    uint64_t now = 0;
    return p && read_local((unsigned char *)p + 8, &now, 8) && now == id;
}
/* How many new scenes: C and D, or one per further slot beyond four (B and the new ones serve every sector
 * but slot 1's). */
static unsigned vsc_extra_count(void) {
    const unsigned n = pilot_slot_count > 4u ? pilot_slot_count - 2u : 2u;
    return n < VSC_EXTRA ? n : VSC_EXTRA;
}
/* B from the image, C, D (E..) new. Frame thread, first frame. */
static void *vsc_new_scene(void) {
    void *self = rid_allocate(0x50);
    if (!self) {
        return NULL;
    }
    vsc_name_t name;
    memset(&name, 0, sizeof(name));
    memcpy(name.text, "Cutscene", 8);
    name.size = 8;
    name.capacity = 15;
    return (vsc_ctor_native ? vsc_ctor_native : (vsc_ctor_fn)(void *)(X4P(VSC_CTOR)))(
            self, &name, 0, VSC_BODIES, VSC_BODIES, VSC_BODIES);
}
/* X4LS_SCENE_A_KEEP (answer.h vsc_a_keeps_sector): read when the scenes are made; on unless it is "0". */
static void vsc_a_keep_read(void) {
    char text[8];
    const DWORD n = GetEnvironmentVariableA("X4LS_SCENE_A_KEEP", text, sizeof(text));
    vsc_a_keep_on = !(n == 1 && text[0] == '0');
}
static int vsc_create(void) {
    void *b = NULL;
    if (!read_local(X4P(VSC_SCENE_B), &b, 8) || !b) {
        return 0;
    }
    void *made[VSC_EXTRA];
    const unsigned n = vsc_extra_count();
    for (unsigned i = 0; i < n; i++) {
        if (!(made[i] = vsc_new_scene())) {
            return 0;
        }
    }
    memset(vsc_entries, 0, sizeof(vsc_entries));
    vsc_entries[0].scene = b;
    vsc_view_forget();
    memset(&vsc_a, 0, sizeof(vsc_a));
    read_local(X4P(VSC_SCENE_A), &vsc_a.scene, 8);
    for (unsigned i = 0; i < n; i++) {
        vsc_entries[1 + i].scene = made[i];
        vsc_extra[i] = made[i];
    }
    vsc_a_keep_read();
    vsc_created = 1;
    return 1;
}
/* No body left in a scene: its PhysicsSystem (scene+0x20) counts none (+0x28) and has none in its
 * active list (+0x680), the physics trace's num= and bodies=. Unreadable is not empty. */
static int vsc_empty(void *scene) {
    unsigned char *system = NULL;
    uint32_t num = 1;
    uint64_t active = 1;
    return scene && read_local((unsigned char *)scene + 0x20, &system, 8) && system &&
           x4_physics_system_read_body_count_at(system, &num, 4) && read_local(system + 0x680, &active, 8) &&
           !num && !active;
}
/* 0 held, still waiting or no scene (an entry beyond vsc_extra_count), 1 free (never used or the grace over),
 * 2 free early (released and empty). */
static int vsc_free(const vsc_entry_t *e, uint64_t tick) {
    if (e->sector || !e->scene) {
        return 0;
    }
    if (!e->released || tick >= e->released + VSC_GRACE) {
        return 1;
    }
    return vsc_empty(e->scene) ? 2 : 0;
}
/* The table for this frame, from the latched view points; home is view point 1's sector (A's). */
static int vsc_a_pin_from(void *scene, void *next);
/* On returning from a spacesuit the latched suit can lose its parent before the ship replaces it.
 * A still holds the zone and all its bodies. Treating that sector as foreign even for one query
 * gives a second player there a new scene, which the next latch keeps for both players. The
 * walkers then leave A, but their floors stay behind. Use the held zone only in this gap. */
static void *vsc_home_sector(void *home) {
    if (home || !vsc_anchor_latch || !vsc_a.scene || vsc_a.sector) {
        return home;
    }
    void *zone = NULL;
    return x4_physics_scene_read_anchor_at(vsc_a.scene, &zone, sizeof(zone))
                   ? rc_ancestor(zone, X4_CLASS_SECTOR)
                   : NULL;
}
static void vsc_latch_home(uint64_t tick, void *current) {
    void *const home = vsc_home_sector(current);
    vsc_arrival_room = NULL; /* the arrival is the latched view point's from here (vsc_arrival_note) */
    void *points[VIEW_MAX], *sectors[VIEW_MAX], *own[VIEW_MAX];
    memset(points, 0, sizeof(points));
    memset(sectors, 0, sizeof(sectors));
    memset(own, 0, sizeof(own));
    for (unsigned k = 0; k < VSC_ENTRIES; k++) {
        vsc_entries[k].point = NULL;
    }
    vsc_a.point = NULL;
    /* 'latch': view point 1 is no longer in A's anchor sector and another view point stays there: A is pinned
     * to that sector before the table is built, as X4's camera call would have been met in 'native'. */
    if (vsc_anchor_latch && vsc_a.scene && !vsc_a.sector && home && vsc_a_pin_from(vsc_a.scene, home)) {
        ++vsc_pins_latch;
    }
    /* View point 1's sector is X4's own A's, unless the table holds that sector (it had a scene before view
     * point 1 came) or A is pinned to another sector (then view point 1's needs a table scene like any
     * other). */
    int home_native = home != NULL;
    for (unsigned k = 0; home && k < VSC_ENTRIES; k++) {
        if (vsc_entries[k].sector == home) {
            home_native = 0;
        }
    }
    if (vsc_a.sector && vsc_a.sector != home) {
        home_native = 0;
    }
    /* Who still holds a scene: the first view point in slot order. The others in a held sector need nothing
     * more. */
    for (unsigned i = 0; i < view_count && i < VIEW_MAX; i++) {
        points[i] = x4_component_pointer(view_points[i]);
        sectors[i] = i ? (vsc_read_ok(points[i], view_ids[i]) ? rc_ancestor(points[i], 0x58) : NULL) : home;
        /* A's, pinned. */
        if (sectors[i] && vsc_a.sector && sectors[i] == vsc_a.sector) {
            if (!vsc_a.point) {
                vsc_a.point = points[i];
                vsc_a.view = i;
            }
            sectors[i] = NULL;
        }
        if (home_native && sectors[i] == home) {
            sectors[i] = NULL;
        }
        own[i] = sectors[i];
        if (!sectors[i]) {
            continue;
        }
        for (unsigned k = 0; k < VSC_ENTRIES; k++) {
            if (vsc_entries[k].sector == sectors[i]) {
                if (!vsc_entries[k].point) {
                    vsc_entries[k].point = points[i];
                    vsc_entries[k].view = i;
                    if (!i && vsc_view_entry[0] != (int)k) {
                        ++vsc_keeps;
                    }
                }
                sectors[i] = NULL;
                break;
            }
        }
    }
    /* A goes back to X4 when nobody is left in its sector, or when view point 1 is in it again. */
    if (vsc_a.sector && (!vsc_a.point || vsc_a.sector == home)) {
        vsc_a.sector = NULL;
        vsc_a.point = NULL;
        ++vsc_unpins;
    }
    /* A view point whose sector's scene nobody holds any more and whose new sector has none: the scene goes
     * with it. */
    for (unsigned i = 1; i < view_count && i < VIEW_MAX; i++) {
        const int k = vsc_view_entry[i];
        if (!sectors[i] || k < 0 || (unsigned)k >= VSC_ENTRIES || vsc_view_id[i] != view_ids[i]) {
            continue;
        }
        vsc_entry_t *const e = &vsc_entries[k];
        int held = 0;
        if (!e->sector || e->point) {
            continue;
        }
        for (unsigned j = 0; j < VSC_ENTRIES; j++) {
            held |= vsc_entries[j].sector == sectors[i];
        }
        if (held) {
            continue;
        }
        e->point = points[i];
        e->view = i;
        e->released = 0;
        MemoryBarrier();
        e->sector = sectors[i];
        ++vsc_follows;
    }
    /* Nobody in it any more: back to the pool once empty, after the grace at the latest. */
    for (unsigned k = 0; k < VSC_ENTRIES; k++) {
        if (vsc_entries[k].sector && !vsc_entries[k].point) {
            vsc_entries[k].sector = NULL;
            vsc_entries[k].released = tick;
            ++vsc_releases;
        }
    }
    /* New sectors, in slot order, to the first free scene (B first). */
    vsc_blocked_now = 0;
    for (unsigned i = 0; i < view_count && i < VIEW_MAX; i++) {
        if (!sectors[i]) {
            continue;
        }
        int held = 0;
        for (unsigned k = 0; k < VSC_ENTRIES; k++) {
            held |= vsc_entries[k].sector == sectors[i];
        }
        if (held) {
            continue;
        }
        unsigned k = 0;
        int free = 0;
        while (k < VSC_ENTRIES && !(free = vsc_free(&vsc_entries[k], tick))) {
            ++k;
        }
        if (k == VSC_ENTRIES) {
            ++vsc_blocked_now;
            continue;
        }
        if (free == 2) {
            ++vsc_early;
        }
        vsc_entries[k].point = points[i];
        vsc_entries[k].view = i;
        vsc_entries[k].released = 0;
        MemoryBarrier();
        vsc_entries[k].sector = sectors[i];
        ++vsc_assigns;
    }
    if (vsc_blocked_now) {
        ++vsc_blocked_ticks;
    }
    vsc_view_forget();
    for (unsigned i = 0; i < view_count && i < VIEW_MAX; i++) {
        for (unsigned k = 0; own[i] && k < VSC_ENTRIES; k++) {
            if (vsc_entries[k].sector == own[i]) {
                vsc_view_entry[i] = (int)k;
                vsc_view_id[i] = view_ids[i];
                break;
            }
        }
    }
}
static void vsc_latch(uint64_t tick) {
    vsc_latch_home(tick, rc_view_sector58);
}
