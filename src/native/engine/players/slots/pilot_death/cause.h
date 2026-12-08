/* Pilot death, part: how a slot's ship died, for the chat's death lines (presentation only). */

/* ---- The cause of a death ---- */

/* X4's KillEvent of a ship names the kill method and the killer. Kept per slot: the last kill of its ship, or
 * of the ship it had at its last death or loss (the event may come after the pass that saw the death). Read
 * only; a delivery off the UI thread is counted, not kept. */
typedef struct {
    uint64_t tick, ship, killer;
    unsigned method, count;
} pdeath_cause_t;
static pdeath_cause_t pdeath_causes[PILOT_SLOTS];
static uint64_t pdeath_cause_ships[PILOT_SLOTS];
static volatile LONG64 pdeath_causes_noted, pdeath_causes_elsewhere;
static void pdeath_cause_note(void *self, void *source, unsigned method, void *killer) {
    uint64_t id = 0, by = 0;
    if (!pdeath_armed || !self || self != source || !read_local((unsigned char *)self + 8, &id, 8) || !id) {
        return;
    }
    for (unsigned k = 1; k <= pilot_slot_count && k <= PILOT_SLOTS; k++) {
        if (pilot_slots[k - 1].runtime != id && pdeath_cause_ships[k - 1] != id) {
            continue;
        }
        if (GetCurrentThreadId() != ui_thread) {
            InterlockedIncrement64(&pdeath_causes_elsewhere);
            return;
        }
        if (!killer || !read_local((unsigned char *)killer + 8, &by, 8)) {
            by = 0;
        }
        pdeath_cause_t *c = &pdeath_causes[k - 1];
        c->tick = stats.issued;
        c->ship = id;
        c->killer = by;
        c->method = method;
        ++c->count;
        InterlockedIncrement64(&pdeath_causes_noted);
        return;
    }
}
/* The slot's last kill (nonzero count) and the ship it had at its last death or loss. */
static int pdeath_cause_of(unsigned k, pdeath_cause_t *out, uint64_t *dead_ship) {
    if (!pdeath_armed || k < 1 || k > pilot_slot_count || k > PILOT_SLOTS || !pdeath_causes[k - 1].count) {
        return 0;
    }
    *out = pdeath_causes[k - 1];
    *dead_ship = pdeath_cause_ships[k - 1];
    return 1;
}
