/* Pilot slots, part: inside slot k's scope ship k's pilot post holds P_k, so X4's ship answers slot k's
 * player as its pilot; outside every scope the post table is as X4 left it. */

/* ---- The ship's pilot post ---- */

/* X4 asks a ship for its pilot from the ship's side: its post table (+0x418, 16-byte entries by post index,
 * the entity at +8). The entry is written at the scope's entry when slot k sits at its controls (or in its
 * seat of a docked ship) and the entry is empty; it goes back at the leave while it is still that ship's and
 * holds P_k. */
#define PSLOT_POSTS 0x418u
static int pslot_post_on;
static unsigned char *volatile *pslot_post_cell[PILOT_SLOTS + 1];
static unsigned char *pslot_post_saved[PILOT_SLOTS + 1];
static volatile LONG64 pslot_post_swaps, pslot_post_same, pslot_post_taken, pslot_post_unreadable,
        pslot_post_lost;
static unsigned char *volatile *pslot_post_cell_of(const pslot_slot *s) {
    unsigned char *table = NULL, *end = NULL;
    uint64_t runtime = 0;
    if (!s->ship || !read_local(s->ship + 8, &runtime, 8) || runtime != s->runtime) {
        return NULL;
    }
    if (!read_local(s->ship + PSLOT_POSTS, &table, 8) || !read_local(s->ship + PSLOT_POSTS + 8, &end, 8) ||
        !table || end < table || (size_t)(end - table) < 16u * ((size_t)s->post + 1u)) {
        return NULL;
    }
    return (unsigned char *volatile *)(table + 16u * (size_t)s->post + 8u);
}
/* Held (native_gate_pilot_slots_post = 'held', an experiment, off): the entry stays P_k after the scope for
 * as long as slot k sits at its controls, as X4's own player sits in it; it goes back once the slot leaves
 * them. */
static volatile LONG64 pslot_post_held, pslot_post_dropped;
static void pslot_post_drop(unsigned k, pslot_slot *s) {
    unsigned char *volatile *cell = pslot_post_cell[k];
    unsigned char *now = NULL;
    if (!cell) {
        return;
    }
    pslot_post_cell[k] = NULL;
    if (pslot_post_cell_of(s) != cell || !read_local((const void *)cell, &now, 8) || now != s->player) {
        InterlockedIncrement64(&pslot_post_lost);
        return;
    }
    *cell = pslot_post_saved[k];
    InterlockedIncrement64(&pslot_post_dropped);
}
static void pslot_post_enter(unsigned k, pslot_slot *s) {
    unsigned char *now = NULL;
    if (pslot_post_cell[k]) { /* held since an earlier scope */
        if (pslot_post_on == 2 && s->seated && !s->walking && s->controller &&
            pslot_post_cell_of(s) == pslot_post_cell[k] &&
            read_local((const void *)pslot_post_cell[k], &now, 8) && now == s->player) {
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
    if (!cell || !read_local((const void *)cell, &now, 8)) {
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
    if (pslot_post_cell_of(s) != cell || !read_local((const void *)cell, &now, 8) || now != s->player) {
        InterlockedIncrement64(&pslot_post_lost);
        return;
    }
    *cell = pslot_post_saved[k];
}
