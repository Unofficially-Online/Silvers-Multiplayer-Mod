/* Pilot fire, part: a slot's missile launchers at its soft target while its secondary trigger is held. */

/* ---- Missiles ---- */

/* Missiles of one slot this tick (end: the window is over or the session stops: whatever shoots stops). */
static void pfire_missiles_stop(pfire_missile_slot *m) {
    for (unsigned l = 0; l < m->count; l++) {
        if (pfire_find(m->launchers[l].runtime) == m->launchers[l].object) {
            ((pfire_shoot_fn)(X4P(PFIRE_STOP)))(m->launchers[l].object);
        }
    }
    m->shooting = 0;
    m->count = 0;
    ++pfire_missile_stops;
}
static uint64_t pfire_slot_target(unsigned slot) {
    const unsigned char *player = uirep_slot_player(slot);
    uint64_t target = 0;
    if (player) {
        read_local(player + PFIRE_SOFT_TARGET, &target, 8);
    }
    return target;
}
static int pfire_missiles_tick(const pilot_slot *s, unsigned slot, uint64_t tick, int end) {
    pfire_missile_slot *m = &pfire_missiles[slot - 1];
    /* In the long-range scan mode the secondary trigger charges the scan (scan_long.h), as in stock. */
    int want = !end && pstk_fire_tick[slot - 1] == tick && pstk_fire2_on[slot - 1] && !scl_mode_on(slot);
    uint64_t target = want ? pfire_slot_target(slot) : 0;
    unsigned char *object = target ? pfire_find(target) : NULL;
    int32_t group = -2;
    read_local(s->object + PFIRE_ACTIVE2, &group, 4);
    if (want && !object) {
        ++pfire_missile_no_target;
    }
    if (m->shooting && (!want || !object || target != m->target || group != m->group)) {
        pfire_missiles_stop(m);
    }
    if (!want || !object || m->shooting) {
        return 1;
    }
    m->count = pfire_collect_in(s->object, m->launchers, PFIRE_GROUPS2, PFIRE_ACTIVE2, PFIRE_LAUNCHER_VTABLE);
    if (!m->count) {
        ++pfire_missile_empty;
        return 1;
    }
    pfire_shoot_at_fn shoot_at = pfire_shoot_at_override ? pfire_shoot_at_override
                                                         : (pfire_shoot_at_fn)(void *)(X4P(PFIRE_SHOOT_AT));
    for (unsigned l = 0; l < m->count; l++) {
        uint64_t list[3] = {0, 0, 0}; /* no further targets: one target, a basic controller */
        shoot_at(m->launchers[l].object, object, list, 0, 0.0f, 0);
    }
    m->shooting = 1;
    m->target = target;
    m->group = group;
    ++pfire_missile_starts;
    return 1;
}
