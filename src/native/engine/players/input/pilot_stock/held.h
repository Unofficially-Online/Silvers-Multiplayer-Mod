/* Pilot stock, part: each slot's held inputs, released with a stop when the slot drops. */

/* ---- Held inputs ---- */

/* Held inputs per slot (drops, pilot_inputs): the last replayed value of every replayable state and range,
 * kept from the replay itself, so the same on every client. A dropped slot's first silent tick replays them
 * released, then X4's STOP action (the occupied ship's engine target to 0): its ship comes to rest under
 * flight assist. */
#define PSTK_ACTION_STOP 0x7bu
static uint32_t pstk_held_states[PILOT_SLOTS][PSTK_COUNT(pstk_replay_states)],
        pstk_held_ranges[PILOT_SLOTS][PSTK_COUNT(pstk_replay_ranges)];
static volatile LONG64 pstk_releases, pstk_released_events;
static void pstk_hold(unsigned slot, const pstk_event *x) {
    if (slot < 1 || slot > PILOT_SLOTS) {
        return;
    }
    if (x->kind == PSTK_STATE) {
        for (unsigned i = 0; i < PSTK_COUNT(pstk_replay_states); i++) {
            if (pstk_replay_states[i] == x->id) {
                pstk_held_states[slot - 1][i] = x->value;
            }
        }
    } else if (x->kind == PSTK_RANGE) {
        for (unsigned i = 0; i < PSTK_COUNT(pstk_replay_ranges); i++) {
            if (pstk_replay_ranges[i] == x->id) {
                pstk_held_ranges[slot - 1][i] = x->value;
            }
        }
    }
}
/* The release record of slot (its held states and ranges back to 0, then stop); the table is cleared. */
static unsigned pstk_release_record(unsigned slot, pstk_record *r) {
    memset(r, 0, sizeof(*r));
    if (slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    for (unsigned i = 0; i < PSTK_COUNT(pstk_replay_states) && r->count + 1 < PSTK_EVENTS_MAX; i++) {
        if (pstk_held_states[slot - 1][i]) {
            r->events[r->count++] = (pstk_event){PSTK_STATE, pstk_replay_states[i], 0};
        }
    }
    for (unsigned i = 0; i < PSTK_COUNT(pstk_replay_ranges) && r->count + 1 < PSTK_EVENTS_MAX; i++) {
        if (pstk_held_ranges[slot - 1][i]) {
            r->events[r->count++] = (pstk_event){PSTK_RANGE, pstk_replay_ranges[i], 0};
        }
    }
    r->events[r->count++] = (pstk_event){PSTK_ACTION, PSTK_ACTION_STOP, 0};
    memset(pstk_held_states[slot - 1], 0, sizeof(pstk_held_states[slot - 1]));
    memset(pstk_held_ranges[slot - 1], 0, sizeof(pstk_held_ranges[slot - 1]));
    InterlockedIncrement64(&pstk_releases);
    InterlockedExchangeAdd64(&pstk_released_events, (LONG64)r->count);
    return r->count;
}
/* Slot's first silent tick after its drop (protocols 4 and 5), or after an ABORT of an absent or rejoinable
 * slot (a hot join's drop): its record of tick - delay is the first one it lacks. */
static int pstk_release_due(unsigned slot, uint64_t tick) {
    if (tick < pilot_delay || slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    const uint64_t c = tick - pilot_delay;
    if (pilot_slot_dropped(slot, c)) {
        return c == pilot_drop_from[slot - 1];
    }
    return pilot_slot_absent(slot) && pilot_until[slot - 1] != UINT64_MAX && c == pilot_until[slot - 1] &&
           pilot_from[slot - 1] < c;
}
