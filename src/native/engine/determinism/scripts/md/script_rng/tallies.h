/* Script RNG, part: per-tick ordinals, tallies and census rows. */

/* Per-tick (owner, stream, detail) ordinals; 0 when the bounded table is
 * exhausted. A slot of an older epoch is empty, so a new tick clears the
 * table with one increment instead of a 6 MB memset. */
static uint64_t script_rng_ordinal(uint64_t owner, uint64_t stream, uint64_t detail) {
    stream = lockstep_mix(stream ^ lockstep_mix(detail));
    unsigned first = (unsigned)(lockstep_mix(owner ^ lockstep_mix(stream)) & (SCRIPT_RNG_TABLE - 1));
    for (unsigned n = 0; n < SCRIPT_RNG_PROBES; n++) {
        script_rng_slot *s = &script_rng_slots[(first + n) & (SCRIPT_RNG_TABLE - 1)];
        if (s->epoch != script_rng_epoch) {
            s->epoch = script_rng_epoch;
            s->owner = owner;
            s->stream = stream;
            s->count = 1;
            return 1;
        }
        if (s->owner == owner && s->stream == stream) {
            return ++s->count;
        }
    }
    return 0;
}
static void script_rng_roll(uint64_t tick) {
    if (script_rng_now.open && script_rng_now.tick == tick && script_rng_now.phase == (unsigned)boot_phase) {
        return;
    }
    if (script_rng_now.open) {
        script_rng_last = script_rng_now;
    }
    memset(&script_rng_now, 0, sizeof(script_rng_now));
    script_rng_now.tick = tick;
    script_rng_now.phase = (unsigned)boot_phase;
    script_rng_now.open = 1;
    if (!++script_rng_epoch) {
        memset(script_rng_slots, 0, sizeof(script_rng_slots));
        script_rng_epoch = 1;
    }
}
static void script_rng_push(const script_rng_frame *f, uint64_t exit, uint32_t draws) {
    LONG64 index = InterlockedIncrement64(&script_rng_cursor) - 1;
    script_rng_row_t *r = &script_rng_ring[(uint64_t)index % SCRIPT_RNG_RING];
    r->tick = f->tick;
    r->owner = f->id.owner;
    r->stream = f->id.stream;
    r->detail = f->id.detail;
    r->ordinal = f->ordinal;
    r->key = f->key;
    r->parent = f->parent_key;
    r->seed = f->seed;
    r->exit = exit;
    r->caller = f->saved;
    r->draws = draws;
    r->depth = f->depth;
    r->source = (uint8_t)f->source;
    r->state = (uint8_t)f->state;
    r->kind = (uint8_t)f->id.kind;
    r->instance = (uint8_t)f->id.instance;
    r->seeded = (uint8_t)f->seeded;
    r->why = (uint8_t)f->why;
    memcpy(r->name, f->id.name, sizeof(r->name));
    r->pc_begin = f->pc_begin;
    r->pc_end = f->pc_end;
    r->range_begin = f->range_begin;
    r->range_end = f->range_end;
}
static void script_rng_record(const script_rng_frame *f, uint64_t exit) {
    uint32_t draws = script_rng_steps(f->seed, exit);
    if (f->state == SR_OUTER) {
        ++script_rng_now.outer;
    } else {
        ++script_rng_now.child;
    }
    if (draws == UINT32_MAX) {
        ++script_rng_now.unknown;
        ++script_rng_draws_unknown;
    } else {
        script_rng_now.draws += draws;
        script_rng_draws += draws;
    }
    script_rng_now.keyset += lockstep_mix(f->key);
    script_rng_now.drawset += lockstep_mix(f->key ^ ((uint64_t)draws * 0x9e3779b97f4a7c15ULL));
    if (script_rng_rows) {
        script_rng_push(f, exit, draws);
    }
}
/* Option 1: an outermost unkeyed scope ran on the natural word (seed); its
 * row is census evidence only, outside every tally. */
static void script_rng_record_unkeyed(const script_rng_frame *f, uint64_t exit) {
    if (!script_rng_rows) {
        return;
    }
    ++script_rng_unkeyed_rows;
    script_rng_push(f, exit, script_rng_steps(f->seed, exit));
}
static void script_rng_spent(uint64_t since) {
    uint64_t spent = script_rng_tsc() - since;
    script_rng_now.self += spent;
    script_rng_self += spent;
}
