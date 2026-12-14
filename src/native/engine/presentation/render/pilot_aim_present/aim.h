/* Pilot aim present, part: X4's aim and lock rules on that sample now, and X4's lead. */

/* X4's lead of a gun on a target in space (815330): 1 with a finite, nonzero point. */
static int paimp_lead(unsigned char *gun, unsigned char *target, void *space, float out[3]) {
    _Alignas(16) float point[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if (!paimp_fn.lead || !paimp_fn.lead(gun, point, target, space)) {
        return 0;
    }
    if (!isfinite(point[0]) || !isfinite(point[1]) || !isfinite(point[2]) ||
        (point[0] == 0.0f && point[1] == 0.0f && point[2] == 0.0f)) {
        return 0;
    }
    memcpy(out, point, 12);
    return 1;
}
/* X4's aim rules (paim_aim's) on this client's sample now, for one of its own guns, in space: 1 aiming
 * (*locked, and the point when point is given), 0 at rest or no fresh sample. Quiet: no simulation counter
 * moves. */
static int paimp_aim_now(unsigned slot, unsigned char *gun, void *space, float point[3], int *locked) {
    unsigned char *ship = slot >= 1 && slot <= PILOT_SLOTS ? pilot_slots[slot - 1].object : NULL;
    float t[16], q[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    *locked = 0;
    if (!ship || !gun || !space || !pstk_fn.transform || !paimp_fresh()) {
        return 0;
    }
    const unsigned char steer = paimp_sample.steer;
    if (!(steer & (PAIM_STEER_MANUAL | PAIM_STEER_ASSIST))) {
        return 0;
    }
    int aiming = 0;
    paim_quiet = 1;
    if (steer & PAIM_STEER_MANUAL) {
        pstk_identity(t);
        pstk_fn.transform(ship, t, space, 0);
        pstk_apply(t, paimp_sample.now, q);
        if (isfinite(q[0]) && isfinite(q[1]) && isfinite(q[2])) {
            aiming = 1;
            if (point) {
                memcpy(point, q, 12);
            }
            unsigned char *target = steer & PAIM_STEER_ASSIST ? paim_assist_target(slot, gun, 0) : NULL;
            float cone = 0.0f, min_distance = 0.0f, cosine = 0.0f;
            if (target && paim_config(&cone, &min_distance) &&
                paim_cone(slot, q, target, gun, space, cone, &cosine) &&
                paim_lock_ok(target, gun, min_distance)) {
                *locked = !point || paimp_lead(gun, target, space, point);
            }
        }
    } else { /* the aim assist alone: the lock on a target in the gun's range */
        unsigned char *target = paim_assist_target(slot, gun, 1);
        float cone = 0.0f, min_distance = 0.0f;
        if (target && paim_config(&cone, &min_distance) && paim_lock_ok(target, gun, min_distance) &&
            (!point || paimp_lead(gun, target, space, point))) {
            aiming = *locked = 1;
        }
    }
    paim_quiet = 0;
    return aiming;
}
/* The space the presentation works in: the zone of the slot's player. */
static void *paimp_space(unsigned slot) {
    const unsigned char *player = uirep_slot_player(slot);
    return player && pstk_fn.zone ? pstk_fn.zone((unsigned char *)player) : NULL;
}
/* Slot 34 at GetAimAssistState for one of this client's own guns: X4's lock rule on the sample now. */
static unsigned char paimp_locked_answer(void *controller, uintptr_t from, int *answered) {
    unsigned char *gun = NULL;
    int locked = 0;
    *answered = 0;
    if (!paimp_armed || from != (uintptr_t)(X4P(PAIMP_STATE_RETURN)) || GetCurrentThreadId() != ui_thread ||
        !(gun = paim_own_gun(controller))) {
        return 0;
    }
    const unsigned slot = paimp_own();
    void *space = paimp_space(slot);
    if (!space || !paimp_fresh()) {
        ++paimp_stale;
        return 0;
    } /* no sample: X4's answer from the simulation's lock */
    paimp_aim_now(slot, gun, space, NULL, &locked);
    *answered = 1;
    ++paimp_icons;
    if (locked) {
        ++paimp_icon_locks;
    }
    return (unsigned char)locked;
}
