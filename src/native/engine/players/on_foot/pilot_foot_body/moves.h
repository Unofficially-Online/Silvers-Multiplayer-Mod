/* Pilot foot body, part: X4's per-frame Move, in the slot's scope. */

/* ---- X4's per-frame Move, in the slot's scope ---- */

/* X4's Move of a player (the dock it asked for, the autopilot's upkeep, timers) must run in that slot's
 * scope, also while its body is parked off the tree. A scope that cannot open leaves a call as it was. */
static volatile LONG64 pfbody_moves_scoped, pfbody_moves_parked, pfbody_moves_plain;
/* Before X4's Move of a player: slot k's scope opened when it is P_k (k), else 0. */
static unsigned pfbody_move_enter(void *self) {
    for (unsigned k = 2; self && k <= PILOT_SLOTS; k++) {
        if (pslots[k].player == self) {
            if (!pslots[k].seated || pstk_scope_slot == k) {
                return 0;
            }
            if (!pslot_enter(k)) {
                InterlockedIncrement64(&pfbody_moves_plain);
                return 0;
            }
            InterlockedIncrement64(&pfbody_moves_scoped);
            return k;
        }
    }
    return 0;
}
/* After it: the scope closed. */
static void pfbody_move_leave(unsigned k) {
    if (!pslot_leave(k)) {
        pslot_async("move_leave");
    }
}
/* After X4's own player's Move: the seated slots whose body is not in the tree, each to run in its scope. */
static unsigned pfbody_move_parked(void *self, void **out, unsigned capacity) {
    unsigned n = 0;
    if (!self || self != (void *)pslot_p1 || pstk_scope_slot) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS && n < capacity; k++) {
        pslot_slot *s = &pslots[k];
        if (!(pslot_mask >> (k - 1) & 1u) || !s->seated || !s->player || (pfbody_mask >> (k - 1) & 1u) ||
            pslot_ship_dying(s)) {
            continue;
        }
        if (!pslot_can_enter(k)) {
            InterlockedIncrement64(&pfbody_moves_plain);
            continue;
        }
        out[n++] = s->player;
        InterlockedIncrement64(&pfbody_moves_parked);
    }
    return n;
}
