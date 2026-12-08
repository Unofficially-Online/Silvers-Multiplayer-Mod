/* Pilot foot body, part: the pass and the park. */

/* ---- The pass and the park ---- */

/* The pass: phase 0 before the slots' part (stop+1: off before the seats' release), phase 1 after it (take-1:
 * on after the seats; live: checks). */
static int pfbody_pass(uint64_t tick, int phase) {
    uint64_t take = pilot_start - PILOT_SUPPRESS_LEAD;
    if (!pfbody_armed) {
        return 1;
    }
    if (pfbody_failed) {
        return 0;
    }
    if (phase == 0) {
        if (tick != pilot_stop + 1) {
            return 1;
        }
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (!pfbody_disconnect_slot(k)) {
                return 0;
            }
        }
        if (!pfbody_kill_uninstall()) {
            return pfbody_fail("body_kill_restore"); /* no body left for it to guard */
        }
        pfbody_stage = "released";
        return 1;
    }
    if (tick + 1 == take) {
        if (!pfbody_kill_install()) {
            return pfbody_fail("body_kill_install"); /* before the first body is in a room */
        }
        /* A seat without a cockpit room has no player slot to sit at: no body (counted), not a stop. */
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (!(pslot_mask >> (k - 1) & 1u) || !pilot_slot_enrolled(k, take)) {
                continue; /* absent (hot join): its body after its seat */
            }
            if (!pfbody_seat_ok(k)) {
                InterlockedIncrement64(&pfbody_roomless);
                continue;
            }
            pjoin_mark(k, PJOIN_CONNECT, 0);
            const int ok = pfbody_connect_slot(k);
            pjoin_mark(k, PJOIN_CONNECT, 1);
            if (!ok) {
                return 0;
            }
        }
        pfbody_stage = "connected";
        return 1;
    }
    if (tick >= take && tick <= pilot_stop) {
        InterlockedIncrement64(&pfbody_checks);
        if (!pfbody_kill_intact()) {
            return pfbody_fail("body_kill_lost");
        }
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (!(pfbody_mask >> (k - 1) & 1u)) {
                continue;
            }
            if (!pslots[k].seated) {
                return pfbody_fail("body_unseated");
            }
            if (pfbody_parent(&pslots[k]) != pslots[k].room) {
                return pfbody_fail("body_moved");
            }
        }
        pfbody_stage = pfbody_parked ? "parked" : "live";
    }
    return 1;
}
/* Anyone off its seat now: slot 1 leaving or walking, a slot k walking or getting up in this tick's records.
 * Docked and at a post count as seated: a parked player's ship computer gets no updates from X4. */
static int pfbody_someone_up(uint64_t tick) {
    return (pfoot_armed && pfoot_state != PFOOT_SEATED && pfoot_state != PFOOT_DOCKED &&
            pfoot_state != PFOOT_POST) ||
           pfslot_any_walking() || pfslot_getup_due(tick);
}
/* After slot 1's replay and the staging of slots 2..N, before their replay and X4's event phase: every body
 * off the tree while anyone is up; back after PFBODY_SETTLE ticks of everyone seated. */
static int pfbody_guard(uint64_t tick) {
    uint64_t take = pilot_start - PILOT_SUPPRESS_LEAD;
    if (!pfbody_armed) {
        return 1;
    }
    if (pfbody_failed) {
        return 0;
    }
    if (tick < take || tick > pilot_stop) {
        return 1;
    }
    /* A join save after this step: X4 loads a save with one player only, so every body leaves the tree. */
    const int join_save = pjoin_park_tick && tick == pjoin_park_tick;
    if (join_save) {
        pjoin_park_tick = 0;
        pjoin_last_park = tick;
        InterlockedIncrement64(&pjoin_parks);
    }
    if (pfbody_someone_up(tick) || join_save) {
        pfbody_seated_since = 0;
        memset(pfbody_back, 0, sizeof(pfbody_back));
        if (!pfbody_mask) {
            return 1;
        }
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (!pfbody_disconnect_slot_as(k, 1)) {
                return 0; /* parked: the seats go on */
            }
        }
        if (!pfbody_parked) {
            InterlockedIncrement64(&pfbody_parks);
        }
        pfbody_parked = 1;
        pfbody_stage = "parked";
        return 1;
    }
    /* A body whose seat is none any more (the death module takes it off before it ends a seat): off. */
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if ((pfbody_mask >> (k - 1) & 1u) && !pfbody_seat_ok(k) && !pfbody_disconnect_slot(k)) {
            return 0;
        }
    }
    if (pfbody_parked) {
        if (!pfbody_seated_since) {
            pfbody_seated_since = tick;
        }
        if (tick < pfbody_seated_since + PFBODY_SETTLE) {
            return 1;
        }
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (pfbody_seat_ok(k) && !(pfbody_mask >> (k - 1) & 1u) && !pfbody_connect_slot(k)) {
                return 0;
            }
        }
        pfbody_parked = 0;
        pfbody_seated_since = 0;
        memset(pfbody_back, 0, sizeof(pfbody_back));
        InterlockedIncrement64(&pfbody_unparks);
        pfbody_stage = "live";
        return 1;
    }
    /* A seat again while the other bodies stayed (a respawn): its body after PFBODY_SETTLE ticks. */
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (!pfbody_seat_ok(k) || (pfbody_mask >> (k - 1) & 1u)) {
            pfbody_back[k] = 0;
            continue;
        }
        if (!pfbody_back[k]) {
            pfbody_back[k] = tick;
        }
        if (tick < pfbody_back[k] + PFBODY_SETTLE) {
            continue;
        }
        if (!pfbody_connect_slot(k)) {
            return 0;
        }
        pfbody_back[k] = 0;
        InterlockedIncrement64(&pfbody_returns);
    }
    return 1;
}
