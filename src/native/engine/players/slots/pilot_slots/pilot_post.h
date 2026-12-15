/* Pilot slots, part: inside slot k's scope ship k's pilot post holds P_k, so X4's ship answers slot k's
 * player as its pilot; outside every scope the post table is as X4 left it. */

/* ---- The ship's pilot post ---- */

/* X4 asks a ship for its pilot from the ship's side: its post table (+0x418, 16-byte entries by post index,
 * the entity at +8). The entry is written at the scope's entry when slot k sits at its controls (or in its
 * seat of a docked ship) and the entry is empty; it goes back at the leave while it is still that ship's and
 * holds P_k. The state is in c_shared.h (the tests read it by name). */
static unsigned char *volatile *pslot_post_cell_of(const pslot_slot *s) {
    unsigned char *table = NULL, *end = NULL;
    uint64_t runtime = 0;
    if (!s->ship || !x4_component_read_runtime_id_at(s->ship, &runtime, 8) || runtime != s->runtime) {
        return NULL;
    }
    if (!x4_std_vector_read_begin_at(s->ship + PSLOT_POSTS, &table, 8) ||
        !x4_std_vector_read_end_at(s->ship + PSLOT_POSTS, &end, 8) || !table || end < table ||
        (size_t)(end - table) < 16u * ((size_t)s->post + 1u)) {
        return NULL;
    }
    return (unsigned char *volatile *)(table + 16u * (size_t)s->post + 8u);
}
static int pslot_post_read(unsigned char *volatile *cell, unsigned char **now) {
    return read_local((const void *)cell, now, 8);
}

/* Held (native_gate_pilot_slots_post = 'held', an experiment, off): the entry stays P_k after the scope for
 * as long as slot k sits at its controls, as X4's own player sits in it; it goes back once the slot leaves
 * them. */
static void pslot_post_drop(unsigned k, pslot_slot *s) {
    unsigned char *volatile *cell = pslot_post_cell[k];
    unsigned char *now = NULL;
    if (!cell) {
        return;
    }
    pslot_post_cell[k] = NULL;
    if (pslot_post_cell_of(s) != cell || !pslot_post_read(cell, &now) || now != s->player) {
        InterlockedIncrement64(&pslot_post_lost);
        return;
    }
    *cell = pslot_post_saved[k];
    InterlockedIncrement64(&pslot_post_dropped);
}
/* Standing clears the player's controlled-object entry. Restore it on every successful take. */
static void pslot_seat_vector(pslot_slot *s) {
    if (!pslot_vector_on || !s->ship || s->post >= PSLOT_VEC_MAX - 1 || s->vector[s->post] == s->ship) {
        return;
    }
    s->vector[s->post] = s->ship;
    InterlockedIncrement64(&pslot_vector_restored);
}
static void pslot_post_enter_cell(unsigned k, pslot_slot *s) {
    unsigned char *now = NULL;
    if (pslot_post_cell[k]) { /* held since an earlier scope */
        if (pslot_post_on == 2 && s->seated && !s->walking && s->controller &&
            pslot_post_cell_of(s) == pslot_post_cell[k] && pslot_post_read(pslot_post_cell[k], &now) &&
            now == s->player) {
            return;
        }
        pslot_post_drop(k, s);
    }
    pslot_post_cell[k] = NULL;
    /* at its controls, or in its seat of a docked ship, where X4's own player stays at the pilot post too */
    if (!pslot_post_on || !s->seated || s->walking || !(s->controller || s->docked)) {
        return;
    }
    unsigned char *volatile *cell = pslot_post_cell_of(s);
    if (!cell || !pslot_post_read(cell, &now)) {
        InterlockedIncrement64(&pslot_post_unreadable);
        return;
    }
    if (now == s->player) {
        InterlockedIncrement64(&pslot_post_same);
        return;
    }
    if (now) {
        InterlockedIncrement64(&pslot_post_taken);
        return;
    } /* somebody X4 put there: theirs */
    pslot_post_saved[k] = now;
    *cell = s->player;
    pslot_post_cell[k] = cell;
    InterlockedIncrement64(&pslot_post_swaps);
}
static void pslot_post_leave(unsigned k, pslot_slot *s) {
    unsigned char *volatile *cell = pslot_post_cell[k];
    unsigned char *now = NULL;
    if (!cell) {
        return;
    }
    if (pslot_post_on == 2 && s->seated && !s->walking && s->controller) {
        InterlockedIncrement64(&pslot_post_held);
        return;
    } /* held */
    pslot_post_cell[k] = NULL;
    if (pslot_post_cell_of(s) != cell || !pslot_post_read(cell, &now) || now != s->player) {
        InterlockedIncrement64(&pslot_post_lost);
        return;
    }
    *cell = pslot_post_saved[k];
}

/* Find the first ship above the player. An invalid class method is a missing pilot answer. */
typedef unsigned char (*pslot_class_fn)(void *, int);
static unsigned char *pslot_ship_above(unsigned char *c) {
    for (unsigned depth = 0; c && depth < 32; depth++) {
        pslot_class_fn *vt = NULL;
        if (!x4_component_read_vtable_at(c, &vt, 8) || !vt) {
            return NULL;
        }
        unsigned char ship = 0;
        __try {
            ship = vt[X4_SLOT_COMPONENT_IS_CLASS](c, X4_COMPONENT_CLASS_SHIP);
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            return NULL;
        }
        if (ship) {
            return c;
        }
        if (!x4_component_read_parent_at(c, &c, 8)) {
            return NULL;
        }
    }
    return NULL;
}

/* Inspect the pilot answer after the post has settled, without changing it. The missing bits distinguish
 * an empty post, a different pilot, a missing vector entry, the wrong parent ship and a rejected pilot. */
static void pslot_post_diag(unsigned k, const pslot_slot *s) {
    unsigned char *now = NULL, *parent = NULL, *begin = NULL, *end = NULL, *at = NULL, *first = NULL;
    unsigned miss = 0;
    int flag = 0;
    pslot_pq_state[k] = (s->seated ? 1u : 0u) | (s->walking ? 2u : 0u) | (s->controller ? 4u : 0u) |
                        (s->docked ? 8u : 0u);
    if (!pslot_post_on || !s->seated || s->walking || !(s->controller || s->docked) || !s->player) {
        return;
    }
    unsigned char *volatile *cell = pslot_post_cell_of(s);
    if (!cell || !pslot_post_read(cell, &now) || !now) {
        miss |= 1u;
    } else if (now != s->player) {
        miss |= 2u;
    }
    if (!x4_entity_read_occupied_begin_at(s->player, &begin, 8) ||
        !x4_entity_read_occupied_end_at(s->player, &end, 8) || !begin || end < begin ||
        (size_t)(end - begin) / 8u <= (size_t)s->post || !read_local(begin + 8u * (size_t)s->post, &at, 8) ||
        at != s->ship) {
        miss |= 4u;
    }
    for (unsigned char *p = begin; p && p < end && p < begin + 8u * PSLOT_VEC_MAX; p += 8) {
        if (read_local(p, &first, 8) && first) {
            break;
        }
        first = NULL;
    }
    if (!first || !x4_component_read_parent_at(s->player, &parent, 8) || pslot_ship_above(parent) != first) {
        miss |= 8u;
    }
    if (!x4_player_read_word_6a08_at(s->player, &flag, 4) || flag) {
        miss |= 16u;
    }
    pslot_pq_miss[k] = miss;
    InterlockedIncrement64(&pslot_pq_checks[k]);
}

static void pslot_post_enter(unsigned k, pslot_slot *s) {
    pslot_post_enter_cell(k, s);
    pslot_post_diag(k, s);
}
