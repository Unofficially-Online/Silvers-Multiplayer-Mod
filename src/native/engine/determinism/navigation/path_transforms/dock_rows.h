/* Path transforms, part: dock rows and dock gate rows (diagnostic). */

/* ---- Dock rows (diagnostic) ---- */

/* A row per call of a dock site inside a Steering update: the ship, the outcome, the thread class, the result
 * (sim=) and the raw inputs of the step's range test between the two dock calls (slot=, local=, range=,
 * timer=, flags=). Two clients' rows compare as sequences per ship. Read-only. */
static void *ptf_gates_alloc(void);
static int ptf_dock_rows_arm(void) {
    if (ptf_installed) {
        return ptf_dock_rows;
    }
    if (!ptf_gates_alloc()) {
        return 0;
    }
    ptf_dock_rows = 1;
    return 1;
}
static void ptf_dock_row(unsigned site, const unsigned char *a, const unsigned char *b, const float *out,
                         unsigned cls, unsigned outcome) {
    const unsigned char *model = flight_current_model, *slot = flight_current_slot;
    unsigned char *agent = NULL, *ship = NULL;
    if (!ptf_ring || !model || !slot || !read_local(model + 0x10, &agent, 8) || !agent ||
        !x4_navigation_agent_read_component_at(agent, &ship, 8)) {
        return;
    }
    if (InterlockedIncrement64(&ptf_tick_rows) > (LONG64)PTF_ROWS_PER_TICK) {
        InterlockedIncrement64(&ptf_dropped);
        return;
    }
    unsigned char in[64];
    memset(in, 0, sizeof(in));
    uint32_t bank = 0;
    if (ptf_test_read_bank) {
        bank = *ptf_test_read_bank;
    } else if (!read_local(X4P(PTF_BANK_INDEX), &bank, 4)) {
        bank = 0xffu;
    }
    float p[4] = {0}, v[4] = {0}, r[3] = {0};
    uint64_t pending = 0, list[2] = {0, 0};
    (void)read_local(slot, p, 16);
    if (bank <= 1u) {
        (void)read_local(agent + X4_OFF_NAVIGATION_AGENT_APPROACH + 0x10u * bank, v, 16);
    }
    (void)x4_steering_flight_control_model_read_target_offset_at(model, r, 12);
    memcpy(in, p, 16);
    memcpy(in + 16, v, 16);
    memcpy(in + 32, r, 12);
    (void)read_local(agent + 0xf5c, in + 44, 1);
    (void)read_local(agent + 0xac8, in + 45, 1);
    in[46] = x4_steering_flight_control_model_read_path_at(model, list, 16) && list[0] == list[1];
    in[47] = (unsigned char)bank;
    (void)x4_steering_flight_control_model_read_dock_next_check_at(model, in + 48, 8);
    /* The step's range test: the approach point is dock_point's result m applied to v. */
    if (site == PTF_SITE_DOCK) {
        float q[3];
        for (unsigned i = 0; i < 3; i++) {
            q[i] = v[2] * out[12 + i] + v[0] * out[4 + i] + v[1] * out[8 + i] + out[i];
        }
        const float d =
                (q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]);
        in[56] = d < r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
    }
    in[57] = x4_steering_flight_control_model_read_path_job_at(model, &pending, 8) && pending;
    LONG64 index = InterlockedIncrement64(&ptf_rows) - 1;
    ptf_row_t *row = &ptf_ring[(uint64_t)index % PTF_RING];
    InterlockedExchange64(&row->ready, 0);
    row->tick = stats.issued;
    row->site = site;
    row->mode = (unsigned)ptf_mode;
    row->differs = 0;
    row->object = 0;
    row->a = ptf_ref(a);
    row->b = ptf_ref(b);
    memset(&row->obj, 0, sizeof(row->obj));
    row->ctrl_vt = cls;
    row->time = ptf_last_time;
    row->win = outcome + 1u;
    row->dock = 1;
    row->ship = ptf_ref(ship);
    memcpy(row->sim, out, sizeof(row->sim));
    memcpy(row->native, in, sizeof(row->native));
    InterlockedExchange64(&row->ready, index + 1);
}

/* ---- Dock gate rows (diagnostic, with the dock rows) ---- */

/* A row per ship whenever the dock branch's entry tuple changes, read at the start of every Steering update:
 * from its first update with the dock flag set (new=1) to the first without, when the ship is forgotten.
 * Keyed by the ship and its runtime ID. Ships without an update for PTF_GATE_FORGET ticks are forgotten at
 * the next multiple of it, the same on every client. Read-only. */
#define PTF_GATES 16384u
#define PTF_GATE_FORGET 600u
/* A ship: its runtime ID, the tick of its last update, its full and cheap updates, the last tuple. */
typedef struct {
    const unsigned char *ship;
    uint64_t id, seen, full, cheap;
    unsigned char tuple[32];
} ptf_gate_t;
/* The table, allocated at the dock rows' arm; under ptf_gate_lock: the Steering updates, the gate tick. */
static ptf_gate_t *ptf_gates;
static unsigned ptf_gate_count;
static uint64_t ptf_gate_full; /* ships not kept: the table was full */
static SRWLOCK ptf_gate_lock = SRWLOCK_INIT;
static void *ptf_gates_alloc(void) {
    if (!ptf_gates) {
        ptf_gates =
                VirtualAlloc(NULL, sizeof(ptf_gate_t) * PTF_GATES, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    return ptf_gates;
}
static unsigned ptf_gate_slot(const void *ship) {
    return (unsigned)(((uint64_t)(uintptr_t)ship * 0x9e3779b97f4a7c15ull) >> 50) & (PTF_GATES - 1u);
}
static ptf_gate_t *ptf_gate_find(const unsigned char *ship) {
    for (unsigned i = ptf_gate_slot(ship), n = 0; n < PTF_GATES; i = (i + 1) & (PTF_GATES - 1u), n++) {
        if (!ptf_gates[i].ship) {
            return NULL;
        }
        if (ptf_gates[i].ship == ship) {
            return &ptf_gates[i];
        }
    }
    return NULL;
}
static ptf_gate_t *ptf_gate_insert(const unsigned char *ship) {
    if (ptf_gate_count >= PTF_GATES * 3u / 4u) {
        ++ptf_gate_full;
        return NULL;
    }
    unsigned i = ptf_gate_slot(ship);
    while (ptf_gates[i].ship) {
        i = (i + 1) & (PTF_GATES - 1u);
    }
    memset(&ptf_gates[i], 0, sizeof(ptf_gates[i]));
    ptf_gates[i].ship = ship;
    ++ptf_gate_count;
    return &ptf_gates[i];
}
/* Linear probing: the backward shift keeps every chain whole. */
static void ptf_gate_erase(ptf_gate_t *e) {
    unsigned i = (unsigned)(e - ptf_gates), j = i;
    memset(&ptf_gates[i], 0, sizeof(ptf_gates[i]));
    --ptf_gate_count;
    for (;;) {
        j = (j + 1) & (PTF_GATES - 1u);
        if (!ptf_gates[j].ship) {
            return;
        }
        const unsigned home = ptf_gate_slot(ptf_gates[j].ship);
        if ((j > i && (home <= i || home > j)) || (j < i && home <= i && home > j)) {
            ptf_gates[i] = ptf_gates[j];
            memset(&ptf_gates[j], 0, sizeof(ptf_gates[j]));
            i = j;
        }
    }
}
/* Gate tick (main thread, no pass running): forget the ships not updated for PTF_GATE_FORGET ticks. */
static void ptf_gate_sweep(uint64_t now) {
    if (!ptf_gates) {
        return;
    }
    AcquireSRWLockExclusive(&ptf_gate_lock);
    for (int again = 1; again;) {
        again = 0;
        for (unsigned i = 0; i < PTF_GATES; i++) {
            if (ptf_gates[i].ship && ptf_gates[i].seen + PTF_GATE_FORGET <= now) {
                ptf_gate_erase(&ptf_gates[i]);
                again = 1;
            }
        }
    }
    ReleaseSRWLockExclusive(&ptf_gate_lock);
}
static void ptf_gate_note(const unsigned char *model, double time, unsigned char cheap) {
    unsigned char *agent = NULL, *ship = NULL;
    uint64_t id = 0;
    unsigned char f5c = 0;
    if (!ptf_dock_rows || !ptf_gates || !ptf_ring || !model || !read_local(model + 0x10, &agent, 8) ||
        !agent || !x4_navigation_agent_read_component_at(agent, &ship, 8) || !ship ||
        !read_local(ship + 8, &id, 8)) {
        return;
    }
    (void)read_local(agent + 0xf5c, &f5c, 1);
    unsigned char t[32], in[64];
    memset(t, 0, sizeof(t));
    memset(in, 0, sizeof(in));
    uint32_t bank = 0;
    uint64_t pending = 0, list[2] = {0, 0}, dock = 0;
    int32_t m68 = 0;
    double timer = 0.0;
    if (ptf_test_read_bank) {
        bank = *ptf_test_read_bank;
    } else if (!read_local(X4P(PTF_BANK_INDEX), &bank, 4)) {
        bank = 0xffu;
    }
    t[0] = x4_steering_flight_control_model_read_path_job_at(model, &pending, 8) && pending;
    t[1] = f5c;
    (void)read_local(agent + 0xac8, t + 2, 1);
    (void)read_local(model + 0x68, &m68, 4);
    t[3] = m68 != 0;
    t[4] = x4_steering_flight_control_model_read_path_at(model, list, 16) && list[0] == list[1];
    (void)x4_steering_flight_control_model_read_dock_next_check_at(model, &timer, 8);
    t[5] = !(time <= timer); /* the step skips the check while time <= timer (NaN: checks) */
    if (bank <= 1u) {
        (void)read_local(agent + X4_OFF_NAVIGATION_AGENT_DOCK_IDS + 8u * bank, &dock, 8);
    }
    unsigned klass = WORLD_KEY_NONE;
    const uint64_t key = dock ? world_identity_key(dock, &klass) : 0;
    memcpy(t + 8, &timer, 8);
    memcpy(t + 16, &key, 8);
    memcpy(t + 24, &klass, 4);
    t[28] = dock != 0;
    AcquireSRWLockExclusive(&ptf_gate_lock);
    ptf_gate_t *e = ptf_gate_find(ship);
    if (e && e->id != id) {
        ptf_gate_erase(e);
        e = NULL;
    } /* a new ship at a dead one's address */
    const int fresh = !e;
    if (!e && (!f5c || !(e = ptf_gate_insert(ship)))) {
        ReleaseSRWLockExclusive(&ptf_gate_lock);
        return;
    }
    e->id = id;
    e->seen = stats.issued;
    if (cheap) {
        ++e->cheap;
    } else {
        ++e->full;
    }
    if (!fresh && !memcmp(e->tuple, t, sizeof(t))) {
        ReleaseSRWLockExclusive(&ptf_gate_lock);
        return;
    }
    memcpy(e->tuple, t, sizeof(t));
    memcpy(in, t, sizeof(t));
    memcpy(in + 32, &m68, 4);
    in[36] = (unsigned char)fresh;
    in[37] = cheap != 0;
    in[38] = (unsigned char)bank;
    memcpy(in + 40, &e->full, 8);
    memcpy(in + 48, &e->cheap, 8);
    if (!f5c) {
        ptf_gate_erase(e);
    }
    ReleaseSRWLockExclusive(&ptf_gate_lock);
    if (InterlockedIncrement64(&ptf_tick_rows) > (LONG64)PTF_ROWS_PER_TICK) {
        InterlockedIncrement64(&ptf_dropped);
        return;
    }
    LONG64 index = InterlockedIncrement64(&ptf_rows) - 1;
    ptf_row_t *row = &ptf_ring[(uint64_t)index % PTF_RING];
    InterlockedExchange64(&row->ready, 0);
    row->tick = stats.issued;
    row->site = PTF_SITE_DOCK;
    row->mode = (unsigned)ptf_mode;
    row->differs = 0;
    row->object = 0;
    memset(&row->a, 0, sizeof(row->a));
    memset(&row->b, 0, sizeof(row->b));
    memset(&row->obj, 0, sizeof(row->obj));
    row->ctrl_vt = 0;
    row->time = time;
    row->win = 0;
    row->dock = 3;
    row->ship = ptf_ref(ship);
    memset(row->sim, 0, sizeof(row->sim));
    memcpy(row->native, in, sizeof(row->native));
    InterlockedExchange64(&row->ready, index + 1);
}
