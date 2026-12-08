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

/* ---- The stall mark ---- */

/* TOGGLE_SETA_MODE (0xe1) is refused for every slot unless SETA for every player is armed (session/seta.h):
 * one player's SETA would set the speed of everybody's game. */
static int seta_armed; /* session/seta.h */
/* The stall mark (PSTK_FLAG_HITCH): the wall time of this client's last capture and of its last save (a save
 * holds every client's step on purpose, session/join/join.h). */
static ULONGLONG pstk_capture_ms, pstk_hold_ms;
static volatile LONG64 pstk_hitches;
/* The stall mark of a capture at wall time now (SETA armed): PSTK_HITCH_MS or more since this client's last
 * capture, no save of its own between; the capture's time noted. */
static unsigned char pstk_hitch_mark(ULONGLONG now) {
    const int hitch = seta_armed && pstk_capture_ms && now - pstk_capture_ms >= PSTK_HITCH_MS &&
                      pstk_hold_ms < pstk_capture_ms;
    pstk_capture_ms = now;
    if (hitch) {
        InterlockedIncrement64(&pstk_hitches);
    }
    return hitch ? (unsigned char)PSTK_FLAG_HITCH : 0u;
}
