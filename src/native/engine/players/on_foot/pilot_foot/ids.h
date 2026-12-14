/* Pilot foot, part: replay ids and failing. */

/* ---- Replay ids ---- */

/* Which of this module's ids (0: none). */
static unsigned pfoot_id(unsigned kind, int id) {
    if (kind == 1u) { /* PSTK_STATE */
        if ((id >= 0x1a && id <= 0x24) || id == 0x57) {
            return PFOOT_WALK_ID;
        }
        if (id == (int)PFOOT_PICK_CLICK) {
            return uics_hooks_wanted() ? PFOOT_NONE : PFOOT_REFUSE_ID;
        }
    }
    if (kind == 2u) { /* PSTK_RANGE */
        if (id >= 0xd && id <= 0x10) {
            return PFOOT_WALK_ID;
        }
        if (id == 7 || id == 8) {
            return PFOOT_SPLIT_ID;
        }
    }
    if (kind == 0u && (id == 0xdc || id == (int)PFOOT_GET_UP)) {
        return PFOOT_WALK_ID; /* FP_RUN, GET_UP */
    }
    return PFOOT_NONE;
}
/* Mouselook is slot 1's walking input while this client's FIRST_PERSON context is on or slot 1 walks. */
static int pfoot_split_now(void) {
    return pfoot_on || pfoot_local_fp == 1;
}
/* A handler a replayed walking id may reach (beside pstk_handler_ok's). */
static int pfoot_handler_ok(unsigned kind, int id, const void *handler) {
    if (!pfoot_armed || !handler || !pfoot_id(kind, id)) {
        return 0;
    }
    for (unsigned i = 0; i < 3; i++) {
        if (handler == pfoot_handler_ptrs[i]) {
            return 1;
        }
    }
    return 0;
}
/* The replay of a mouselook range runs the walking handler only (the camera's is presentation). */
static int pfoot_replay_skips(unsigned kind, int id, const void *handler) {
    return pfoot_armed && pfoot_id(kind, id) == PFOOT_SPLIT_ID && handler != pfoot_handler_ptrs[1];
}

/* ---- Failing ---- */

static void pfoot_fail_async(const char *why);
/* Stop reason 185 with this why. */
static int pfoot_fail(const char *why) {
    pfoot_why = why;
    pfoot_stage = "failed";
    pfoot_failed = 1;
    return 0;
}
