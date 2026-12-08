/* Traffic rows, part: queue rows (diagnostic) and the network walk. */

/* ---- Queue rows (diagnostic; the table is unlocked: counts and rows only) ---- */

typedef void (*tq_sim_fn)(void *, void *);
typedef char (*tq_check_fn)(void *);
typedef void **(*tq_late_fn)(void *, void **, void *);
typedef char (*tq_member_fn)(void *);
static tq_sim_fn tq_sim_native;
static tq_check_fn tq_check_native;
static tq_late_fn tq_late_native; /* tests only */
static volatile LONG64 tq_early_count, tq_late_count, tq_sim_count, tq_outside_count;
static struct {
    void *object;
    uint32_t count;
} tq_table[TQ_TABLE];
static void tq_reset(void) {
    tq_early_count = tq_late_count = tq_sim_count = tq_outside_count = 0;
    memset(tq_table, 0, sizeof(tq_table));
}
/* The slot of an object in the table (0 when full). */
static uint32_t *tq_last(void *object) {
    uint64_t h = lockstep_mix((uint64_t)(uintptr_t)object);
    for (unsigned probe = 0; probe < TQ_TABLE; probe++) {
        unsigned i = (unsigned)((h + probe) % TQ_TABLE);
        if (tq_table[i].object == object) {
            return &tq_table[i].count;
        }
        if (!tq_table[i].object) {
            tq_table[i].object = object;
            tq_table[i].count = 0;
            return &tq_table[i].count;
        }
    }
    return NULL;
}
/* A network's traffic objects, in its order. */
static unsigned tq_objects(unsigned char *network, unsigned char *out[], unsigned cap) {
    unsigned n = 0;
    unsigned char *first = NULL, **array = NULL;
    uint64_t capacity = 0, count = 0;
    if (!network || !read_local(network + 0x40, &first, 8)) {
        return 0;
    }
    if (first && n < cap) {
        out[n++] = first;
    }
    if (!read_local(network + 0x368, &capacity, 8) || !read_local(network + 0x370, &count, 8)) {
        return n;
    }
    if (capacity == 100) {
        array = (unsigned char **)(network + 0x48);
    } else if (!read_local(network + 0x48, &array, 8) || !array) {
        return n;
    }
    for (uint64_t i = 0; i < count && n < cap; i++) {
        unsigned char *o = NULL;
        if (read_local(&array[i], &o, 8) && o) {
            out[n++] = o;
        }
    }
    return n;
}
static uint32_t tq_queued(unsigned char *object) {
    uint64_t c = 0;
    read_local(object + 0x2b8, &c, 8);
    return (uint32_t)c;
}
/* Rows for every object whose queue grew since its last count; then the counts are current. */
static void tq_note(void *network, uint32_t site, volatile LONG64 *counter) {
    unsigned char *objects[128];
    const unsigned n = tq_objects(network, objects, 128);
    for (unsigned i = 0; i < n; i++) {
        uint32_t *last = tq_last(objects[i]);
        if (!last) {
            continue;
        }
        const uint32_t now = tq_queued(objects[i]);
        if (now > *last) {
            InterlockedIncrement64(counter);
            rc_pick_note_ab(site, objects[i], RC_OBJ_R12_TRAFFIC, 0, *last, now, i);
        }
        *last = now;
    }
}
/* 0x8be72a: the ship's place for the arrival test; a row with how far it is from its member's place. */
typedef void (*tq_arrive_fn)(void *, float *, double, void *, unsigned char);
static tq_arrive_fn tq_arrive_native; /* tests only */
static volatile LONG64 tq_arrive_count;
static void tq_arrive(void *ship, float *out, double time, void *space, unsigned char flag) {
    InterlockedIncrement64(&rc_stub_calls[TQ_ARRIVE_CALL]);
    (tq_arrive_native ? tq_arrive_native : (tq_arrive_fn)(void *)(X4P(rc_calls[TQ_ARRIVE_CALL].target)))(
            ship, out, time, space, flag);
    if (!rc_pick_rows_ticks || !ship || !out) {
        return;
    }
    const float *place = out - 16;
    const float at = (float)time;
    const float delta[3] = {place[0] - out[0], place[1] - out[1], place[2] - out[2]};
    uint32_t ab[3];
    memcpy(&ab[0], &at, 4);
    memcpy(&ab[1], &place[0], 4);
    memcpy(&ab[2], &out[0], 4);
    InterlockedIncrement64(&tq_arrive_count);
    rc_pick_note_full(0x113u, ship, RC_OBJ_RDI, 0, delta, ab);
}
/* 0x834c95: Zone::Move's own queue (0x82d680 -> 0x8bd190) when the zone is flagged. */
static void tq_sim(void *network, void *zone) {
    InterlockedIncrement64(&rc_stub_calls[TQ_SIM_CALL]);
    /* Growth since the last count, before Zone::Move's own queue: outside. */
    tq_note(network, 0x10du, &tq_outside_count);
    (tq_sim_native ? tq_sim_native : (tq_sim_fn)(void *)(X4P(rc_calls[TQ_SIM_CALL].target)))(network, zone);
    tq_note(network, 0x10cu, &tq_sim_count);
}
