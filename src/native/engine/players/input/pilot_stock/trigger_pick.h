/* Pilot stock, part: the triggers and the camera pick a record carries, and the stall mark. */

/* ---- Triggers and picks ---- */

static void pstk_pick_replay(unsigned slot, uint64_t tick, const pstk_record *r) {
    if (slot < 1 || slot > PILOT_SLOTS) {
        return;
    }
    pstk_pick_state *p = &pstk_picks[slot - 1];
    memset(p, 0, sizeof(*p));
    p->tick = tick;
    if (r && (r->flags & PSTK_FLAG_PICK)) {
        p->pick = r->pick;
        memcpy(p->point, r->pick_point, 16);
        memcpy(p->vector, r->pick_vector, 16);
        p->distance = r->pick_distance;
    }
}
static int pstk_focused(void);
/* The secondary trigger the record carries: only with pilot fire and the UI replay's missile family. */
static int pstk_fire2_held(void) {
    return pfire_armed && (uirep_families & UIREP_FAMILY_MISSILES) &&
           (((pnat_fire_buttons() & 4) && pstk_focused()) || pstk_fire2_scripted);
}
