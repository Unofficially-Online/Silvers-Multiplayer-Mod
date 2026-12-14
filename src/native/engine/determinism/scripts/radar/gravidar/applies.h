/* Gravidar, part: the fixture actors' applies, and a unit's portable key. */

static unsigned gravidar_actor(void *unit) {
    uint64_t id, actual;
    if (!read_local((unsigned char *)unit + 8, &id, 8) || !id) {
        return 0;
    }
    for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
        if (id == actor_ids[i] && actor_components[i]) {
            if (!read_local((unsigned char *)actor_components[i] + 8, &actual, 8) || id != actual) {
                InterlockedIncrement64(&gravidar_failures);
                return 0;
            }
            return i + 1;
        }
    }
    return 0;
}
static void gravidar_execute(gravidar_unit_fn original, gravidar_sample *s, unsigned actor, uint64_t *rng,
                             void *unit, void *queue, void *result) {
    uint64_t saved = *rng;
    const int restore_rng = gravidar_seeded;
    __try {
        if (restore_rng) {
            *rng = actor_seed(0x5241444152554e49ULL, stats.issued, actor, 0, s->calls, 0);
        }
        s->rng_before = *rng;
        original(unit, queue, result);
        s->rng_after = *rng;
    } __finally {
        DWORD error = GetLastError();
        if (restore_rng) {
            *rng = saved;
        }
        if (AbnormalTermination()) {
            InterlockedIncrement64(&gravidar_failures);
        }
        SetLastError(error);
    }
}

/* ---- Keyed units ---- */

/* Every unit applied in a gated frame draws from a word keyed by its portable ID and the tick, restored after
 * it. Units without a portable ID keep the natural stream (unkeyed). */
static volatile LONG64 gravidar_keyed, gravidar_unkeyed, gravidar_key_failures, gravidar_key_created;
/* The unit's portable key: saved ID, created ID (portable keys on) or 0. */
static uint64_t gravidar_unit_key(uint64_t runtime, unsigned *klass) {
    return world_identity_key(runtime, klass);
}
