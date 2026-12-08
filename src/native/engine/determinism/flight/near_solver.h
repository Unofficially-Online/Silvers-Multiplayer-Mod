/* Near solver (measurement, off by default): how well ships X4 flies could be drawn ahead of the simulation.
 * X4's steering step calls the motion solver through a stub here that copies the solver block of the first N
 * ships after X4's call; our own thread flies each copy 10 steps on and compares 5, 7 and 10 steps ahead
 * with what X4 then did. Nothing is drawn from it, nothing of the simulation is written, nothing waits.
 * Turn on: native_gate_own_solver_near = N (1..16); needs native_gate_own_solver 'observe' or 'both'.
 * History: docs/native/history/own_solver.md */

/* How it works.
 * An AI ship at close range is flown by the solver of own_solver.h, in its Agent's block. The steering step
 * writes the wanted velocities and calls the solver, on X4's pathing workers. The stub runs X4's call and
 * copies the block after it for the first N ships that call; a ship that stops calling frees its place, and
 * the first place is the own ship's, for its autopilot. At the end of the step our thread flies each copy on,
 * the wanted velocities held, and keeps three poses.
 * A ship placed elsewhere, or that missed a step, starts anew. */

/* Entry points.
 *   nsolv_arm(count)                     gate.own_solver_near(N): UI thread, after gate.own_solver
 *   nsolv_hook(block, ...)               called by X4 through the stub, on X4's pathing workers
 *   nsolv_frame(tick, out, capacity)     gate.own_solver_frame, step slot 6, UI thread: wakes our thread
 *   nsolv_main(unused)                   our own thread: flies the copies
 *   nsolv_status(out, capacity)          appended to gate.own_solver_status
 *   nsolv_overlaps, nsolv_unpatch_copy   core/gate.c: other modules' pins see X4's bytes
 *   nsolv_restore()                      core/gate.c at the stop */

/* Switches: native_gate_own_solver_near (diagnostic, off by default; tools/dev/native_gate_defaults.lua).
 * Status: the near= fields of the OWN_SOLVER row (per ship and per horizon 5, 7, 10: how far off it was, at
 * its velocity, at its velocity and turn rate, and flown by the solver) and of own_solver_status. */

/* ---- X4 facts ---- */

#define NSOLV_SITE 0xec92c0u
#define NSOLV_STEER X4_RVA_STEERING_FLIGHT_CONTROL_MODEL_STEP
#define NSOLV_STEER_SIZE 10109u
#define NSOLV_STEER_SHA "bff420d07fb655ff195560b395af5decc0ab5b2ecf9691481e578eb3282eb796"
#define NSOLV_AGENT_BLOCK 0xf80u

/* ---- Ships ---- */

#define NSOLV_SHIPS 16u
#define NSOLV_RING 32u
#define NSOLV_AHEAD 10u
#define NSOLV_KINDS 3u
static const unsigned nsolv_h[NSOLV_KINDS] = {5u, 7u, NSOLV_AHEAD};
typedef struct {
    void *volatile block;
    volatile LONG64 tick[2]; /* the step of states[0], [1]; 0 while one is written */
    osolv_state *states; /* after X4's call, by step, odd and even */
    struct {
        uint64_t tick;
        predict_pose pose;
    } poses[NSOLV_RING];
    struct {
        volatile LONG64 tick;
        predict_pose pose[NSOLV_KINDS];
    } ahead[NSOLV_RING]; /* made at tick */
} nsolv_ship;
/* Places: block claimed by the workers (compare-and-swap), tick by the workers, poses and ahead by the UI
 * thread and our thread. */
static nsolv_ship nsolv_ships[NSOLV_SHIPS];
/* Set on the UI thread at arm and restore. */
static unsigned nsolv_count;
static int nsolv_armed, nsolv_installed;
static volatile LONG nsolv_stop, nsolv_failed;
static const char *nsolv_stage = "off";
static unsigned char *nsolv_page;
static osolv_state *nsolv_work;
static HANDLE nsolv_thread, nsolv_event;
/* Interlocked counters of the hook. */
static volatile LONG64 nsolv_tick, nsolv_copies, nsolv_twice, nsolv_late, nsolv_copy_ns;
/* Our thread's: the floating-point control word it runs with, its time per step, the ships it flew. */
static unsigned nsolv_csr;
static double nsolv_us, nsolv_us_sum, nsolv_us_max;
static uint64_t nsolv_us_n, nsolv_flown; /* the thread: a step's ships */
/* Tests: X4's solver. */
static osolv_fn nsolv_test_fn;
/* The own ship's place, 0, is kept for it: its Agent calls only while the autopilot flies. */
static void *volatile nsolv_own;
static nsolv_ship *nsolv_find(void *block) {
    for (unsigned i = 0; i < nsolv_count; i++) {
        if (nsolv_ships[i].block == block) {
            return &nsolv_ships[i];
        }
    }
    for (unsigned i = nsolv_count > 1 && block != nsolv_own; i < nsolv_count; i++) {
        if (!nsolv_ships[i].block &&
            !InterlockedCompareExchangePointer((void *volatile *)&nsolv_ships[i].block, block, NULL)) {
            return &nsolv_ships[i];
        }
    }
    return NULL;
}

/* ---- The hook ---- */

static osolv_fn nsolv_original(void) {
    return nsolv_test_fn ? nsolv_test_fn : (osolv_fn)(void *)(X4P(OSOLV_TARGET));
}
static uint64_t nsolv_hook(void *block, void *acceleration, void *local, void *pose, void *velocity) {
    const uint64_t result = nsolv_original()(block, acceleration, local, pose, velocity);
    const uint64_t tick = stats.issued;
    if (!nsolv_armed || nsolv_failed || !stats.active || !tick) {
        return result;
    }
    nsolv_ship *s = nsolv_find(block);
    if (!s) {
        return result;
    }
    const double t = osolv_now_us();
    osolv_state *to = &s->states[tick & 1u];
    if (InterlockedExchange64(&s->tick[tick & 1u], 0) == (LONG64)tick) {
        InterlockedIncrement64(&nsolv_twice);
        return result;
    } /* twice in a step: not a step */
    osolv_copy(to->words, (const uint64_t *)block, OSOLV_WORDS, (uint64_t)(uintptr_t)block,
               (uint64_t)(uintptr_t)nsolv_work->words - (uint64_t)(uintptr_t)block);
    memcpy(to->acceleration, acceleration, 32);
    memcpy(to->local, local, 32);
    memcpy(to->pose, pose, 64);
    memcpy(to->velocity, velocity, 32);
    InterlockedExchange64(&s->tick[tick & 1u], (LONG64)tick);
    InterlockedExchangeAdd64(&nsolv_copy_ns, (LONG64)(1e3 * (osolv_now_us() - t)));
    InterlockedIncrement64(&nsolv_copies);
    return result;
}

/* ---- Our thread ---- */

static int nsolv_fly(const osolv_state *from, predict_pose out[NSOLV_KINDS]) {
    osolv_state *w = nsolv_work;
    memcpy(w, from, sizeof(*w));
    unsigned kind = 0;
    for (unsigned k = 1; k <= NSOLV_AHEAD; k++) {
        double step, time, done;
        memset(w->acceleration, 0, sizeof(w->acceleration));
        memcpy(w->local, w->velocity, sizeof(w->local));
        if (!osolv_clock(w)) {
            return 0;
        }
        memcpy(&step, w->words, 8);
        memcpy(&time, w->words + 8, 8);
        memcpy(&done, (unsigned char *)w->words + 0x218, 8);
        if (!(step > 1e-4) || !isfinite(time) || !isfinite(done) || time - done > 2.0) {
            return 0;
        }
        __try {
            nsolv_original()(w->words, w->acceleration, w->local, w->pose, w->velocity);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            InterlockedExchange(&nsolv_failed, 1);
            nsolv_stage = "fault";
            return 0;
        }
        if (k == nsolv_h[kind]) {
            if (!predict_pose_from_bank(w->pose, &out[kind])) {
                return 0;
            }
            ++kind;
        }
    }
    return 1;
}
static void nsolv_look(uint64_t tick) {
    const double t = osolv_now_us();
    for (unsigned i = 0; i < nsolv_count && !nsolv_failed; i++) {
        nsolv_ship *s = &nsolv_ships[i];
        predict_pose out[NSOLV_KINDS];
        if (!s->block || s->tick[tick & 1u] != (LONG64)tick) {
            continue;
        }
        InterlockedExchange64(&s->ahead[tick % NSOLV_RING].tick, 0);
        if (!nsolv_fly(&s->states[tick & 1u], out)) {
            continue;
        }
        if (s->tick[tick & 1u] != (LONG64)tick) {
            InterlockedIncrement64(&nsolv_late);
            continue;
        } /* two steps late: X4's call wrote over it */
        memcpy(s->ahead[tick % NSOLV_RING].pose, out, sizeof(out));
        InterlockedExchange64(&s->ahead[tick % NSOLV_RING].tick, (LONG64)tick);
        ++nsolv_flown;
    }
    nsolv_us = osolv_now_us() - t;
    nsolv_us_sum += nsolv_us;
    ++nsolv_us_n;
    if (nsolv_us > nsolv_us_max) {
        nsolv_us_max = nsolv_us;
    }
}
static DWORD WINAPI nsolv_main(void *unused) {
    (void)unused;
    fpenv_setcsr(nsolv_csr);
    for (;;) {
        WaitForSingleObject(nsolv_event, INFINITE);
        if (nsolv_stop) {
            return 0;
        }
        if (!nsolv_failed) {
            nsolv_look((uint64_t)nsolv_tick);
        }
    }
}

/* ---- Rows at the end of a step (slot 6, UI thread) ---- */

static void nsolv_free(nsolv_ship *s) {
    s->block = NULL;
    s->tick[0] = s->tick[1] = 0;
    memset(s->poses, 0, sizeof(s->poses));
    for (unsigned i = 0; i < NSOLV_RING; i++) {
        s->ahead[i].tick = 0;
    }
}
/* One prediction kind's part of a ship's row: "/-" when its poses are missing, else the distances and angles of
 * the line and the curve, then those of the solver's pose ahead or "/-" (answers 1 when there is one). */
static int nsolv_kind_part(status_row *row, const nsolv_ship *s, unsigned k, uint64_t tick,
                           const predict_pose *now) {
    const uint64_t from = tick - nsolv_h[k];
    const unsigned f = from % NSOLV_RING, p = (from - 1u) % NSOLV_RING;
    if (s->poses[f].tick != from || s->poses[p].tick != from - 1u) {
        status_append_text(row, "/-");
        return 0;
    }
    double r[6], line[6];
    predict_rates(&s->poses[p].pose, &s->poses[f].pose, PREDICT_DT, r);
    predict_pose a = s->poses[f].pose, b = a;
    memcpy(line, r, sizeof(line));
    line[3] = line[4] = line[5] = 0;
    predict_advance(&a, line, PREDICT_DT * nsolv_h[k]);
    for (unsigned i = 0; i < nsolv_h[k]; i++) {
        predict_advance(&b, r, PREDICT_DT);
    }
    status_append_text(row, "/");
    status_append_general(row, predict_distance(&s->poses[f].pose, now), 3);
    status_append_text(row, ",");
    status_append_general(row, predict_angle(s->poses[f].pose.r, now->r), 3);
    status_append_text(row, "/");
    status_append_general(row, predict_distance(&a, now), 3);
    status_append_text(row, "/");
    status_append_general(row, predict_distance(&b, now), 3);
    status_append_text(row, ",");
    status_append_general(row, predict_angle(b.r, now->r), 3);
    if (s->ahead[f].tick == (LONG64)from) {
        const predict_pose *g = &s->ahead[f].pose[k];
        status_append_text(row, "/");
        status_append_general(row, predict_distance(g, now), 3);
        status_append_text(row, ",");
        status_append_general(row, predict_angle(g->r, now->r), 3);
        return 1;
    }
    status_append_text(row, "/-");
    return 0;
}
static int nsolv_ship_row(nsolv_ship *s, uint64_t tick, int own, char *out, size_t capacity) {
    predict_pose now;
    if (s->tick[tick & 1u] != (LONG64)tick) {
        if (s->block) {
            nsolv_free(s);
        }
        return 0;
    }
    if (!predict_pose_from_bank(s->states[tick & 1u].pose, &now)) {
        return 0;
    }
    const unsigned at = tick % NSOLV_RING, was = (tick - 1u) % NSOLV_RING;
    double v[6] = {0};
    s->poses[at].tick = tick;
    s->poses[at].pose = now;
    if (s->poses[was].tick != tick - 1u) {
        return 0;
    }
    predict_rates(&s->poses[was].pose, &now, PREDICT_DT, v);
    if (s->poses[(tick - 2u) % NSOLV_RING].tick == tick - 2u) { /* placed elsewhere, another zone: anew */
        double b[6];
        predict_rates(&s->poses[(tick - 2u) % NSOLV_RING].pose, &s->poses[was].pose, PREDICT_DT, b);
        const double jump = sqrt((v[0] - b[0]) * (v[0] - b[0]) + (v[1] - b[1]) * (v[1] - b[1]) +
                                 (v[2] - b[2]) * (v[2] - b[2]));
        if (!(jump < 500.0)) {
            memset(s->poses, 0, sizeof(s->poses));
            s->poses[at].tick = tick;
            s->poses[at].pose = now;
            return 0;
        }
    }
    if (tick <= NSOLV_AHEAD + 1u) {
        return 0;
    }
    status_row row = status_continue(out, capacity);
    status_separate(&row);
    status_append_hex(&row, (unsigned)((uintptr_t)s->block >> 4));
    status_append_text(&row, ",");
    status_append_int(&row, own);
    status_append_text(&row, ":");
    status_append_general(&row, sqrt(predict_dot3(v, v)), 4);
    status_append_text(&row, ":");
    status_append_general(&row, sqrt(predict_dot3(v + 3, v + 3)), 3);
    int any = 0;
    for (unsigned k = 0; k < NSOLV_KINDS; k++) {
        any |= nsolv_kind_part(&row, s, k, tick, &now);
    }
    return any ? status_length(&row) : 0;
}
static int nsolv_frame(uint64_t tick, char *out, size_t capacity) {
    if (!nsolv_armed || tick != stats.issued || capacity < 512u) {
        return 0;
    }
    unsigned char *agent = NULL, *mine = NULL;
    const unsigned char *c = osolv_controller();
    if (c && read_local(c + OSOLV_AGENT, &agent, 8) && agent &&
        !read_local(agent + NSOLV_AGENT_BLOCK, &mine, 8)) {
        mine = NULL;
    }
    nsolv_own = mine;
    unsigned ships = 0;
    for (unsigned i = 0; i < nsolv_count; i++) {
        ships += nsolv_ships[i].block != NULL;
    }
    status_row row = status_continue(out, capacity);
    status_key(&row, "near");
    status_append_uint(&row, ships);
    status_append_text(&row, ":");
    status_append_fixed(&row, nsolv_us, 0);
    status_append_text(&row, ":");
    status_append_fixed(&row, nsolv_copies ? 1e-3 * (double)nsolv_copy_ns / (double)nsolv_copies : 0.0, 1);
    for (unsigned i = 0; i < nsolv_count && status_has_room(&row, 400u); i++) {
        /* each ship's row in the room left; one that answers nothing is cleared */
        const int m =
                nsolv_ship_row(&nsolv_ships[i], tick, nsolv_ships[i].block && nsolv_ships[i].block == mine,
                               status_at(&row), status_room(&row));
        if (m > 0) {
            status_counted(&row, m);
        } else {
            *status_at(&row) = 0;
        }
    }
    if (nsolv_thread) {
        InterlockedExchange64(&nsolv_tick, (LONG64)tick);
        SetEvent(nsolv_event);
    }
    return status_length(&row);
}

/* ---- Status ---- */

static int nsolv_status(char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_uint(&row, "near", nsolv_armed ? nsolv_count : 0u);
    status_text(&row, "stage", nsolv_stage);
    status_i64(&row, "copies", nsolv_copies);
    status_i64(&row, "twice", nsolv_twice);
    status_i64(&row, "late", nsolv_late);
    status_fixed(&row, "copy_us", nsolv_copies ? 1e-3 * (double)nsolv_copy_ns / (double)nsolv_copies : 0.0,
                 1);
    status_u64(&row, "flown", nsolv_flown);
    status_key(&row, "thread_us");
    status_append_fixed(&row, nsolv_us_n ? nsolv_us_sum / (double)nsolv_us_n : 0.0, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, nsolv_us_max, 0);
    return status_length(&row);
}

/* ---- The call site ---- */

static int32_t nsolv_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(NSOLV_SITE) + 5));
}
static int nsolv_swap(const void *expected, const void *value) {
    const int32_t e = nsolv_rel(expected), v = nsolv_rel(value);
    unsigned char eb[4], vb[4];
    memcpy(eb, &e, 4);
    memcpy(vb, &v, 4);
    return view_cas_bytes(NSOLV_SITE + 1, eb, vb, 4);
}
static int nsolv_overlaps(const void *source, size_t bytes) {
    if (!*(volatile int *)&nsolv_installed || !image || !source) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source, s = (uintptr_t)(X4P(NSOLV_SITE) + 1);
    return s < a + bytes && s + 4 > a;
}
static void nsolv_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!nsolv_overlaps(source, bytes)) {
        return;
    }
    const int32_t d = nsolv_rel(X4P(OSOLV_TARGET));
    unsigned char rel[4];
    memcpy(rel, &d, 4);
    const uintptr_t a = (uintptr_t)source, s = (uintptr_t)(X4P(NSOLV_SITE) + 1);
    for (unsigned k = 0; k < 4; k++) {
        if (s + k >= a && s + k < a + bytes) {
            ((unsigned char *)copy)[s + k - a] = rel[k];
        }
    }
}
static void nsolv_restore(void) {
    nsolv_armed = 0;
    if (nsolv_installed && nsolv_swap(nsolv_page, X4P(OSOLV_TARGET))) {
        nsolv_installed = 0;
        if (!nsolv_failed) {
            nsolv_stage = "restored";
        }
    }
    if (nsolv_thread) {
        InterlockedExchange(&nsolv_stop, 1);
        SetEvent(nsolv_event);
        if (WaitForSingleObject(nsolv_thread, 2000) == WAIT_OBJECT_0) {
            CloseHandle(nsolv_thread);
            CloseHandle(nsolv_event);
            nsolv_thread = nsolv_event = NULL;
        }
    }
}

/* ---- Arming ---- */

static int nsolv_memory(unsigned count) {
    if (!nsolv_work) {
        nsolv_work = VirtualAlloc(NULL, (1u + 2u * NSOLV_SHIPS) * sizeof(osolv_state),
                                  MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!nsolv_work) {
        return 0;
    }
    for (unsigned i = 0; i < NSOLV_SHIPS; i++) {
        nsolv_ships[i].states = nsolv_work + 1u + 2u * i;
        nsolv_free(&nsolv_ships[i]);
    }
    nsolv_count = count;
    return 1;
}
static int nsolv_arm(unsigned count) {
    if (nsolv_installed) {
        return nsolv_armed && count == nsolv_count;
    }
    unsigned char now[5];
    int32_t d;
    if (!osolv_armed || !osolv_checks || !count || count > NSOLV_SHIPS || GetCurrentThreadId() != ui_thread) {
        nsolv_stage = "state";
        return 0;
    }
    memcpy(now, (const void *)(X4P(NSOLV_SITE)), 5);
    memcpy(&d, now + 1, 4);
    if (now[0] != 0xe8 || d != nsolv_rel(X4P(OSOLV_TARGET)) ||
        ((uintptr_t)(X4P(NSOLV_SITE) + 1) & 15u) > 12u) {
        nsolv_stage = "site";
        return 0;
    }
    if (!hash_ok(X4P(NSOLV_STEER), NSOLV_STEER_SIZE, NSOLV_STEER_SHA)) {
        nsolv_stage = "pins";
        return 0;
    }
    if (!nsolv_memory(count)) {
        nsolv_stage = "memory";
        return 0;
    }
    if (!nsolv_page) {
        nsolv_page = osolv_alloc_page();
    }
    DWORD old, ignored;
    if (!nsolv_page || !VirtualProtect(nsolv_page, 4096, PAGE_READWRITE, &old)) {
        nsolv_stage = "page";
        return 0;
    }
    {
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *target = (void *)nsolv_hook;
        memset(nsolv_page, 0xcc, 64);
        memcpy(nsolv_page, jump, 6);
        memcpy(nsolv_page + 6, &target, 8);
    }
    if (!VirtualProtect(nsolv_page, 4096, PAGE_EXECUTE_READ, &ignored)) {
        nsolv_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), nsolv_page, 64);
    nsolv_csr = fpenv_getcsr();
    nsolv_stop = 0;
    nsolv_failed = 0;
    if (!nsolv_event) {
        nsolv_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    }
    if (!nsolv_thread) {
        nsolv_thread = CreateThread(NULL, 0, nsolv_main, NULL, 0, NULL);
    }
    if (!nsolv_event || !nsolv_thread) {
        nsolv_stage = "thread";
        return 0;
    }
    nsolv_installed = 1;
    if (!nsolv_swap(X4P(OSOLV_TARGET), nsolv_page)) {
        nsolv_installed = 0;
        nsolv_stage = "cas";
        return 0;
    }
    nsolv_armed = 1;
    nsolv_stage = "armed";
    return 1;
}
