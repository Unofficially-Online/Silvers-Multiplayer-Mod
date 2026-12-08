/* Pilot stock, part: which ids ride the record (replay), run on this client only (local) or are refused. */

/* ---- Declared here, defined in modules included later ---- */

/* Slots 2..N on foot (players/on_foot/pilot_foot_slots.h, native_gate_pilot_foot_slots). */
static int pfslot_get_up(unsigned k, double now, uint32_t value);
static int pfslot_frame_text(char *out, size_t capacity);
static int pfslot_status(char *out, size_t capacity);
static void phud_edge(unsigned slot, unsigned char active, double now); /* players/slots/pilot_slots.h */
/* players/slots/pilot_death.h: in its suit GET_UP is void (1), the dock keys are X4's (0) */
static int pvehk_home_key(unsigned k, unsigned id);
/* presentation/ui/scan_mode.h (native_gate_scan_mode): the scan mode for every slot; scm_ship: the ship a
 * slot's mode was started in (its runtime ID); scm_scan_on: the gate steps X4's per-frame scan progress. */
static int scm_armed, scm_scan_on;
static uint64_t scm_starts, scm_stops, scm_unavailable, scm_left, scm_ship[PILOT_SLOTS + 1];
static int scm_frame_slot(unsigned k, double now);
static int scm_scan_step(unsigned char *player, double now);
/* presentation/ui/replay/ui_replay.h: a soft target that left the world */
static void uirep_target_sweep(const unsigned char *player);
/* session/seta.h: md/modes.xml's test for slots 2..N; the receipt's SETA part (nothing unarmed). */
static int seta_may_start(const unsigned char *player);
static int seta_frame_text(char *out, size_t capacity);

/* ---- The id lists ---- */

/* The ids that ride the record, by kind (X4's input ids: actions, states, ranges). */
static const uint16_t pstk_replay_actions[] = {0x7b, 0x12f, 0x131, 0xdd, 0x105, 0x148};
static const uint16_t pstk_replay_states[] = {2,    3,    4,    5,    6,    7,    8,    9,    0xd,
                                              0xe,  0xf,  0x10, 0x11, 0x12, 0x13, 0x5a, 0x70, 0x71,
                                              0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x50, 0x85};
static const uint16_t pstk_replay_ranges[] = {1, 2, 3, 4, 5, 6, 0xa};
/* Refused while the session is live: 0x75 PAUSE, 0x82 QUICKSAVE, 0x83 QUICKLOAD, 0xa0 SAVEGAMEMENU and 0xa1
 * LOADGAMEMENU first (one client's pause, save or load is no part of a session), then the rest (history). */
static const uint16_t pstk_refuse_actions[] = {
        0x75,  0x82,  0x83,  0xa0,  0xa1,  0xe1,  0x130, 0xb3,  0x13f, 0xaf,  0xd3,  0x115, 0x133,
        0x149, 0x157, 0x158, 0x159, 0x15a, 0x15b, 0x15c, 0x15d, 0x15e, 0x15f, 0x160, 0x179, 0x17d,
        0x122, 0x123, 0x8,   0x9,   0xa,   0xb,   0x8b,  0x8c,  0x8d,  0x8e,  0x8f,  0x90,  0x91,
        0x92,  0x93,  0x94,  0x95,  0x96,  0x97,  0x98,  0x99,  0x9a,  0x9b,  0x9c,  0x9d,  0x9e,
        0x141, 0x14a, 0x14b, 0x176, 0x147, 0x81,  0x16c, 0x16d, 0xd0,  0x142, 0x143, 0x107};
static const uint16_t pstk_refuse_states[] = {0x5b, 0x18, 0x19, 0x30, 0x31};
static const uint16_t pstk_refuse_ranges[] = {0x11, 0x12, 0x13, 0x14};
static int pstk_listed(const uint16_t *list, unsigned count, int id) {
    for (unsigned i = 0; i < count; i++) {
        if (list[i] == id) {
            return 1;
        }
    }
    return 0;
}
#define PSTK_COUNT(a) (sizeof(a) / sizeof(*(a)))

/* ---- The verdict ---- */

/* presentation/ui/menus/md_fullscreen.h: the cutscene's keys ride the record; this client's dispatch runs the
 * id's other handlers and records the cutscene handler's part; the replay runs that handler alone. */
static int mfs_key_replayed(unsigned kind, int id);
static int mfs_key_local(unsigned char *map, int id, int scripted);
static void mfs_key_apply(int id);
/* players/slots/cover_slots.h: TOGGLE_COVER and TOGGLE_STANCE ride the record; the replay runs X4's two cases
 * of the player handler for the slot's player, its notice on that slot's own client only. */
static int pcov_key_replayed(unsigned kind, int id);
/* pilot_inputs_lua: the container magnet's key, replayed for another slot, without this client's notice. */
static int pmag_key_walk(void *handler, unsigned kind, int id, uint32_t value);
static void pcov_key_walk(unsigned char *header, unsigned kind, int id, uint32_t value);
static unsigned pstk_verdict(unsigned kind, int id) {
    if (mfs_key_replayed(kind, id)) {
        return PSTK_REPLAY;
    }
    if (pcov_key_replayed(kind, id)) {
        return PSTK_REPLAY; /* the cover and stance keys (players/slots/cover_slots.h) */
    }
    /* Slot 1 on foot (pilot_foot): the walking ids and GET_UP ride the record; mouselook too, split at the
     * local dispatch (pstk_dispatch_split); the pick's interaction click is refused everywhere. */
    if (pfoot_armed) {
        unsigned f = pfoot_id(kind, id);
        if (f == PFOOT_WALK_ID || f == PFOOT_SPLIT_ID) {
            return PSTK_REPLAY;
        }
        if (f == PFOOT_REFUSE_ID) {
            return PSTK_REFUSE;
        }
    }
    /* Match speed follows the soft target: with the target replayed it can be replayed too. */
    if (kind == PSTK_STATE && id == 0x5b && (uirep_families & UIREP_FAMILY_TARGET)) {
        return PSTK_REPLAY;
    }
    /* The UI replay's families: dock and weapon keys ride the record into X4's handlers in the slot's scope;
     * the autopilot key runs on the client's own dispatch, where the UI replay captures its start and
     * stop. */
    if (kind == PSTK_ACTION && (uirep_families & UIREP_FAMILY_DOCK) && (id == 0xaf || id == 0xd3)) {
        return PSTK_REPLAY;
    }
    if (kind == PSTK_ACTION && (uirep_families & UIREP_FAMILY_WEAPONS) &&
        ((id >= 0x8 && id <= 0xb) || (id >= 0x8b && id <= 0x9e) || id == 0x141)) {
        return PSTK_REPLAY;
    }
    if (kind == PSTK_ACTION && (uirep_families & UIREP_FAMILY_AUTOPILOT) && id == 0xb3) {
        return PSTK_LOCAL;
    }
    /* The scan mode's key (scan_mode): it rides the record into X4's mode handler like the travel key. */
    if (kind == PSTK_ACTION && id == 0x130 && scm_armed && (uirep_families & UIREP_FAMILY_TRAVEL)) {
        return PSTK_REPLAY;
    }
    /* The SETA key (session/seta.h): the same, into the handler's SETA case. */
    if (kind == PSTK_ACTION && id == 0xe1 && seta_armed && (uirep_families & UIREP_FAMILY_TRAVEL)) {
        return PSTK_REPLAY;
    }
    /* The scan key on a target: the client's own UI action handles it; the scan's start is captured. */
    if (kind == PSTK_ACTION && id == 0x147 && scm_scan_on && (uirep_families & UIREP_FAMILY_FLIGHT)) {
        return PSTK_LOCAL;
    }
    if (kind == PSTK_ACTION) {
        return pstk_listed(pstk_replay_actions, PSTK_COUNT(pstk_replay_actions), id)   ? PSTK_REPLAY
               : pstk_listed(pstk_refuse_actions, PSTK_COUNT(pstk_refuse_actions), id) ? PSTK_REFUSE
                                                                                       : PSTK_LOCAL;
    }
    if (kind == PSTK_STATE) {
        return pstk_listed(pstk_replay_states, PSTK_COUNT(pstk_replay_states), id)   ? PSTK_REPLAY
               : pstk_listed(pstk_refuse_states, PSTK_COUNT(pstk_refuse_states), id) ? PSTK_REFUSE
                                                                                     : PSTK_LOCAL;
    }
    if (kind == PSTK_RANGE) {
        return pstk_listed(pstk_replay_ranges, PSTK_COUNT(pstk_replay_ranges), id)   ? PSTK_REPLAY
               : pstk_listed(pstk_refuse_ranges, PSTK_COUNT(pstk_refuse_ranges), id) ? PSTK_REFUSE
                                                                                     : PSTK_LOCAL;
    }
    return PSTK_LOCAL;
}
/* Slots 2..N run in a scope whose X4 player is the slot's own: every handler acts on the slot's ship, except
 * the MD activities (travel, long-range scan, SETA): md/modes.xml listens on player.entity, slot 1's for
 * MD. */
static const uint16_t pstk_slot_refused_actions[] = {0x12f, 0x131, 0xe1};
/* presentation/ui/scan_long.h (native_gate_scan_long): the long-range scan mode and charge for every slot. */
static int scl_armed;
static int scl_frame_slot(unsigned k, double now);
static int scl_mode_on(unsigned slot);
static int scl_may_start(unsigned char *player);
static unsigned pstk_verdict_slot(unsigned kind, int id, unsigned slot) {
    unsigned v = pstk_verdict(kind, id);
    /* Slots 2..N walk only with native_gate_pilot_foot_slots (pilot_foot_slots consumes GET_UP). */
    if (slot >= 2 && v == PSTK_REPLAY && pfoot_armed && pfoot_id(kind, id) && !pfslot_armed) {
        return PSTK_REFUSE;
    }
    /* Travel, long-range scan (scan_long) and SETA (seta): the UI replay's adapter acts on the slot's
     * player. */
    if (slot >= 2 && v == PSTK_REPLAY && kind == PSTK_ACTION &&
        pstk_listed(pstk_slot_refused_actions, PSTK_COUNT(pstk_slot_refused_actions), id) &&
        !(id == 0x12f && (uirep_families & UIREP_FAMILY_TRAVEL)) &&
        !(id == 0x131 && scl_armed && (uirep_families & UIREP_FAMILY_TRAVEL)) &&
        !(id == 0xe1 && seta_armed && (uirep_families & UIREP_FAMILY_TRAVEL))) {
        return PSTK_REFUSE;
    }
    return v;
}
/* A record of slot: every event one that slot's record may carry. */
static int pstk_slot_record_ok(const pstk_record *r, unsigned slot) {
    for (unsigned i = 0; i < r->count; i++) {
        if (r->events[i].kind == PSTK_SPACE && slot >= 2 && r->events[i].id != 8) {
            return 0; /* FIRST_PERSON: slot 1's only */
        }
        if (r->events[i].kind == PSTK_ACTION && r->events[i].value && (slot < 2 || !pfslot_armed)) {
            return 0; /* the seat click: slots 2..N only */
        }
        if (r->events[i].kind != PSTK_SPACE &&
            pstk_verdict_slot(r->events[i].kind, r->events[i].id, slot) != PSTK_REPLAY) {
            return 0;
        }
    }
    /* slots 2..N aim with players/input/pilot_aim.h only */
    return slot < 2 || !(r->flags & PSTK_FLAG_AIM) || paim_armed;
}

/* ---- The handlers a replayed id may reach ---- */

/* The stock handlers a replayed id may reach; anything else under a replay id fails closed. The last, weapon
 * groups, for the UI replay only. pnat_use_image makes the pointers (image + RVA). */
static const unsigned pstk_handlers[] = {0xd86c80, 0xd870b0, 0xd87f70, 0x71bac0, 0x71c640, 0xaf1db0};
#define PSTK_HANDLERS (sizeof(pstk_handlers) / sizeof(*pstk_handlers))
static const void *pstk_handler_ptrs[PSTK_HANDLERS];
static int pstk_handler_ok(const void *handler) {
    for (unsigned i = 0; i < PSTK_HANDLERS; i++) {
        if (handler && handler == pstk_handler_ptrs[i]) {
            return 1;
        }
    }
    return 0;
}
