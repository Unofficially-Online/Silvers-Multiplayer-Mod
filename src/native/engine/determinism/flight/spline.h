/* Spline flight: X4's spline flight model update, made to consume each route on the same tick on every PC.
 * A route is computed on X4's calculator thread, and an update used it as soon as it was published, which
 * depended on each PC's speed. Before a model's update, the gate waits (bounded) until its front request is
 * published; under the spline phase the calculator publishes at fixed points and no wait is needed.
 * On in every session: native_gate_spline_diag, _refresh (fresh obstacle geometry), _join, _join_all.
 * History: docs/native/history/spline.md */

/* Entry points.
 *   spline_install(refresh, join)    core/gate.c boot with native_gate_spline_diag, after agent_install
 *   spline_join_all_arm()            gate.spline_join_all: UI thread, before the first admitted frame
 *   spline_update(self, slot, ...)   called by X4 through the swapped vtable entry, on the pathing threads
 *   spline_restore()                 core/gate.c at the stop
 *   spline_state(model, agent, v)    the census: core/gate.c, registry_native.h, snapshot_fixture.h
 *   spline_front(model, f)           diagnostics/watches/motion_watch.h request rows
 * The gate.* methods are in determinism/flight/lua/spline_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_spline_diag       on: installs the hook; boot option bit 33
 *   native_gate_spline_refresh    on: fresh obstacle geometry before each fixture update; bit 34
 *   native_gate_spline_join       on: a fixture's update waits for its published route; bit 35
 *   native_gate_spline_join_all   on: every spline update waits (gate.spline_join_all)
 * Stop reasons: 57 the install failed; 58 a read or a wait failed (spline_failures).
 * Status: none here. gate.spline reads spline_samples (the SPLINE rows); gate.poll reads the counters. */

/* ---- X4 facts ---- */

#define SPLINE_ENTRY X4_RVA_SPLINE_FLIGHT_CONTROL_MODEL_VTABLE_UPDATE
#define SPLINE_UPDATE X4_RVA_SPLINE_FLIGHT_CONTROL_MODEL_UPDATE

/* ---- Samples and counters ---- */

/* One fixture ship's update: model, slot and flight parameters before [0] and after [1], and its pending
 * request. Raw bytes hold pointers: diagnostics, never portable hashes. Written on the pathing threads. */
typedef struct {
    uint64_t tick, calls, time, cheap, applied_cheap, player, waited;
    uint32_t dt, model[2][0x4b0 / 4], slot[2][0x1a0 / 4], params[0x1a0 / 4];
    uint64_t pending_count[2];
    uint32_t pending_status[2], pending_flags[2];
} spline_sample;
/* By actor number - 1. */
static spline_sample spline_samples[ACTOR_CAPACITY];
/* Set on the UI thread at install and restore. */
static int spline_installed, spline_restored, spline_refresh, spline_join;
/* Interlocked counters of the fixture updates. */
static uint64_t spline_calls, spline_failures, spline_refreshes, spline_joins, spline_waits, spline_timeouts;

/* ---- Motion watch hooks (defined in diagnostics/watches/motion_watch.h) ---- */

/* Request rows for watched ships: begin matches the model's agent, seen reads the front request the update
 * will see (after any join), end reads what the update left. */
typedef struct {
    unsigned slot;
    uint32_t count_in, status, flags, points, result, ordinal;
    unsigned char cheap, waited;
} spline_watch_t;
static int motion_spline_begin(void *model, unsigned char cheap, spline_watch_t *w);
static void motion_spline_seen(void *model, spline_watch_t *w);
static void motion_spline_end(void *model, spline_watch_t *w);

/* ---- The pending request deque ---- */

/* The front of a model's pending request deque, its status (0 pending, 1 published) and flags.
 * The update consumes the front request in the first update that finds it published. */
typedef struct {
    uint64_t count;
    uint32_t status, flags;
    unsigned char *front;
} spline_front_t;
static int spline_front(void *model, spline_front_t *f) {
    uint64_t queue[5];
    void *block, *request;
    f->count = 0;
    f->status = 0;
    f->flags = 0;
    f->front = NULL;
    if (!x4_spline_flight_control_model_read_requests_at((unsigned char *)model, queue, sizeof(queue))) {
        return 0;
    }
    f->count = queue[4];
    if (!queue[4]) {
        return 1;
    }
    /* The calculator publishes status and flags under the lock X4's update reads them under. */
    if (!queue[1] || !queue[2] || queue[2] > 4096 || (queue[2] & (queue[2] - 1)) || queue[4] > queue[2] * 2 ||
        !read_local((void *)(uintptr_t)(queue[1] + 8 * ((queue[3] >> 1) & (queue[2] - 1))), &block, 8) ||
        !block || !read_local((unsigned char *)block + 8 * (queue[3] & 1), &request, 8) || !request) {
        return 0;
    }
    f->front = request;
    EnterCriticalSection((CRITICAL_SECTION *)(X4P(X4_RVA_SPLINE_CALCULATOR_RESULT_LOCK)));
    int ok = x4_spline_request_read_done_at((unsigned char *)request, &f->status, 4) &&
             read_local((unsigned char *)request + 0xac, &f->flags, 4);
    LeaveCriticalSection((CRITICAL_SECTION *)(X4P(X4_RVA_SPLINE_CALCULATOR_RESULT_LOCK)));
    return ok;
}
static int spline_pending(spline_sample *s, void *model, unsigned phase) {
    spline_front_t f;
    int ok = spline_front(model, &f);
    s->pending_count[phase] = f.count;
    s->pending_status[phase] = f.status;
    s->pending_flags[phase] = f.flags;
    return ok;
}

/* ---- Waiting for a published route ---- */

/* The bound of every spline update's wait, in ms (a fixture's own is 1000 ms). Set on the UI thread. */
#define SPLINE_JOIN_ALL_TIMEOUT 2000u
static int spline_join_all;
/* Set by determinism/flight/spline_phase.h: under the spline phase no update waits. */
static int scw_phase_on;
/* Interlocked counters of the waits of every update. */
static uint64_t spline_all_joins, spline_all_waits, spline_all_timeouts, spline_all_failures;

/* Wait (bounded) until the front request is published: 1 when none is pending or it is published
 * (f holds it), 0 on an unreadable deque, an unknown status, an unavailable calculator or a
 * timeout. *waited: it had to wait. */
static int spline_join_core(void *model, unsigned timeout, spline_front_t *f, int *waited,
                            volatile LONG64 *joins, volatile LONG64 *waits, volatile LONG64 *timeouts) {
    *waited = 0;
    if (!spline_front(model, f)) {
        return 0;
    }
    if (!f->count) {
        return 1;
    }
    InterlockedIncrement64(joins);
    if (f->status > 1) {
        return 0;
    }
    if (f->status) {
        return 1;
    }
    void *worker, *vtable;
    unsigned char running;
    if (!read_local(X4P(X4_RVA_SPLINE_CALCULATOR_WORKER), &worker, 8) || !worker ||
        !read_local(worker, &vtable, 8) || vtable != X4P(X4_RVA_SPLINE_CALCULATOR_WORKER_VTABLE) ||
        !x4_spline_calculator_read_worker_running_at((unsigned char *)worker, &running, 1) || running != 1) {
        return 0;
    }
    *waited = 1;
    InterlockedIncrement64(waits);
    ULONGLONG started = GetTickCount64();
    /* X4's calculator produces the route: release its lock between reads, never run or cancel its job. */
    while (!f->status) {
        if (GetTickCount64() - started >= timeout) {
            InterlockedIncrement64(timeouts);
            return 0;
        }
        Sleep(1);
        if (!spline_front(model, f) || !f->count || f->status > 1) {
            return 0;
        }
    }
    return 1;
}
static int spline_join_pending(spline_sample *s, void *model, unsigned timeout) {
    spline_front_t f;
    int waited = 0;
    int ok = spline_join_core(model, timeout, &f, &waited, (volatile LONG64 *)&spline_joins,
                              (volatile LONG64 *)&spline_waits, (volatile LONG64 *)&spline_timeouts);
    s->waited = (uint64_t)waited;
    s->pending_count[0] = f.count;
    s->pending_status[0] = f.status;
    s->pending_flags[0] = f.flags;
    return ok;
}

/* ---- Census state ---- */

static int spline_state(void *model, void *agent, uint32_t values[4]) {
    void *vtable, *owner;
    if (!read_local(model, &vtable, 8) ||
        vtable != X4P(SPLINE_ENTRY) - X4_SPLINE_FLIGHT_CONTROL_MODEL_UPDATE_SLOT_OFFSET ||
        !x4_flight_control_model_read_agent_at((unsigned char *)model, &owner, 8) || owner != agent ||
        !read_local((unsigned char *)model + 0xd0, values, 16)) {
        return 0;
    }
    for (unsigned i = 0; i < 4; i++) {
        float f;
        memcpy(&f, values + i, 4);
        if (!isfinite(f)) {
            return 0;
        }
    }
    return 1;
}

/* ---- Fixture updates ---- */

static void spline_observe(flight_fn original, spline_sample *s, void *self, void *agent, void *slot,
                           float dt, double time, unsigned char cheap, unsigned char player) {
    if (s->tick != stats.issued) {
        s->tick = stats.issued;
        s->calls = 0;
    }
    ++s->calls;
    s->cheap = cheap;
    s->applied_cheap = spline_refresh ? 0 : cheap;
    s->player = player;
    s->waited = 0;
    memcpy(&s->dt, &dt, 4);
    memcpy(&s->time, &time, 8);
    if (!read_local(self, s->model[0], sizeof(s->model[0])) ||
        !read_local(slot, s->slot[0], sizeof(s->slot[0])) ||
        !x4_navigation_agent_read_limits_at((unsigned char *)agent, s->params, sizeof(s->params)) ||
        !spline_pending(s, self, 0)) {
        InterlockedIncrement64((volatile LONG64 *)&spline_failures);
    }
    if (spline_join && !scw_phase_on && !spline_join_pending(s, self, 1000)) {
        InterlockedIncrement64((volatile LONG64 *)&spline_failures);
    }
    if (spline_refresh) {
        /* Fresh obstacle geometry; contact membership and avoidance stay X4's. */
        *(double *)((unsigned char *)self + X4_OFF_SPLINE_FLIGHT_CONTROL_MODEL_OBSTACLES_TIME) = -1.0;
        InterlockedIncrement64((volatile LONG64 *)&spline_refreshes);
    }
    original(self, slot, dt, time, (unsigned char)s->applied_cheap, player);
    if (!read_local(self, s->model[1], sizeof(s->model[1])) ||
        !read_local(slot, s->slot[1], sizeof(s->slot[1])) || !spline_pending(s, self, 1)) {
        InterlockedIncrement64((volatile LONG64 *)&spline_failures);
    }
    InterlockedIncrement64((volatile LONG64 *)&spline_calls);
}

/* ---- Other updates ---- */

/* Every spline update that is not a fixture's: the join for all (gated frames
 * only) and the watch's request rows. */
static void spline_other(flight_fn original, void *self, void *slot, float dt, double time,
                         unsigned char cheap, unsigned char player, int gated, unsigned timeout) {
    spline_watch_t w;
    int watched = motion_spline_begin(self, cheap, &w);
    if (gated && spline_join_all && !scw_phase_on) {
        spline_front_t f;
        int waited = 0;
        if (!spline_join_core(self, timeout, &f, &waited, (volatile LONG64 *)&spline_all_joins,
                              (volatile LONG64 *)&spline_all_waits,
                              (volatile LONG64 *)&spline_all_timeouts)) {
            InterlockedIncrement64((volatile LONG64 *)&spline_all_failures);
            InterlockedIncrement64((volatile LONG64 *)&spline_failures);
        }
        w.waited = (unsigned char)waited;
    }
    if (watched) {
        motion_spline_seen(self, &w);
    }
    world_trace_event *event = world_trace_begin(WT_SPLINE, self, slot, dt, time, cheap, player);
    original(self, slot, dt, time, cheap, player);
    world_trace_end(event);
    if (watched) {
        motion_spline_end(self, &w);
    }
}

/* ---- The wrapper ---- */

/* X4 calls it for every spline model's update. */
static void spline_update(void *self, void *slot, float dt, double time, unsigned char cheap,
                          unsigned char player) {
    void *registry_agent;
    if (registry_is_observing() &&
        x4_flight_control_model_read_agent_at((unsigned char *)self, &registry_agent, 8)) {
        registry_observe_owner(registry_agent, X4_OFF_NAVIGATION_AGENT_COMPONENT, REGISTRY_SPLINE);
    }
    flight_fn original = (flight_fn)(X4P(SPLINE_UPDATE));
    void *agent = NULL, *model = NULL;
    int gated = stats.active && boot_phase == 3;
    if (gated && x4_flight_control_model_read_agent_at((unsigned char *)self, &agent, 8)) {
        for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
            if (agent_samples[i].agent == agent && agent_identity(i, agent)) {
                if (!x4_navigation_agent_read_flight_model_at((unsigned char *)agent, &model, 8) ||
                    model != self) {
                    InterlockedIncrement64((volatile LONG64 *)&spline_failures);
                    break;
                }
                spline_observe(original, &spline_samples[i], self, agent, slot, dt, time, cheap, player);
                return;
            }
        }
    }
    spline_other(original, self, slot, dt, time, cheap, player, gated, SPLINE_JOIN_ALL_TIMEOUT);
}

/* ---- Install and restore ---- */

/* Before the first admitted frame, on the MoveWorker: needs the installed
 * spline hook with the join's pins. */
static int spline_join_all_arm(void) {
    if (spline_join_all) {
        return 1;
    }
    if (!spline_installed || !spline_join || !stats.active || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    spline_join_all = 1;
    return 1;
}
static int spline_swap(void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(SPLINE_ENTRY), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)(X4P(SPLINE_ENTRY)), value, expected);
    VirtualProtect(X4P(SPLINE_ENTRY), 8, old, &ignored);
    return actual == expected;
}
static int spline_install(int refresh, int join) {
    if (!boot_mode || !agent_installed || GetModuleHandleW(L"x4lan_fixedtick_64.dll") ||
        !hash_ok(X4P(SPLINE_UPDATE), 16379,
                 "bf700855ab64122b1142dcf3fceda6f41ea67318f70186e0b2944d9dd5bdfcac") ||
        (refresh &&
         (!agent_full || !hash_ok(X4P(0xeaf660), 3671,
                                  "36298ef739653940d9d234e26cd1250fac0fc0a700b5c85ca955ba685a3ba54b"))) ||
        (join &&
         (!agent_full || !(path_options & 1) ||
          !hash_ok(X4P(0x1099650), 629, "8a7a84c0e938f6077cf072946cb6050e594a3a0341c937dd58546e7179ce1ab9") ||
          !hash_ok(X4P(0xec0cb0), 11611,
                   "7e3e1114c607d8ea4717ae26dc7516471ea9aaf3dd0130b761151bda1faa7ffb") ||
          !hash_ok(X4P(0xeb6760), 90, "06cb3e7172633ce43392cdb8921e50a8cf394c9616711b5504b91dce30ee8f73") ||
          !hash_ok(X4P(0xeb55a0), 3420,
                   "4966db7097c45d251774f62b51dc2896cb57157860c3b6a4c0bc21b4e88c4f21"))) ||
        !spline_swap(X4P(SPLINE_UPDATE), (void *)spline_update)) {
        return 0;
    }
    spline_refresh = refresh;
    spline_join = join;
    spline_installed = 1;
    return 1;
}
static void spline_restore(void) {
    if (!spline_installed) {
        return;
    }
    spline_restored = spline_swap((void *)spline_update, X4P(SPLINE_UPDATE));
    if (spline_restored) {
        spline_installed = 0;
    }
}
