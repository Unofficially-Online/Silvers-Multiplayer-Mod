/* Spline phase: X4's route calculator thread runs only at two fixed points of each step.
 * The calculator reads the live world whenever its thread gets to a job, so a busy PC computes a route
 * from another world than the others. The phase holds it, and the main thread drains both its queues.
 * Turn on: native_gate_spline_phase, on in every session.
 * Limits: a job held past 10 s runs anyway and is counted. A drain past 5 s stops the gate (199).
 * History: docs/native/history/spline_calc_watch.md (shared with its watches) */

/* How it works.
 * The entries of X4's route request job and steering path job jump to stubs on our page; trampolines there
 * replay the entries' first instructions. The hooks wait until the main thread opens the phase. The path
 * release opens it before it releases the pathing pass and after it joins it, and waits until both queues are
 * empty; nothing else moves the world meanwhile. The same hooks and page carry the diagnostics of
 * diagnostics/watches/spline_calc_watch.h, which includes this file. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/watches/lua/spline_calc_watch_lua.h.
 *   scw_phase_arm()            lua_spline_phase: the probe, before the first admitted step (session default)
 *   scw_install()              scw_phase_arm, and the diagnostics' arming: the hooks, once
 *   scw_phase_drain(point)     the pathing pass's release (point 0) and after its join (point 1), every step
 *   scw_hook, scw_steer_hook   called by X4's calculator thread through the two patched entries
 *   scw_overlaps, scw_unpatch_copy   the gate's pin and copy helpers: X4's own bytes under the patches
 *   scw_check(), scw_owned()   every gate tick and the ownership list: rows flushed, sites ours, else 199
 *   scw_restore()              finish(), at the stop: a held calculator runs on, X4's bytes back
 *   scw_status(out, size)      lua_spline_calc_watch_status: one row for the phase and its diagnostics
 * Also read: scw_frame_open and scw_frame_qpc, set by core/gate.c around the gated frame;
 * scw_phase_on, read by determinism/flight/spline.h (the join is not needed while the phase holds). */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_spline_phase   on in every session: routes and steering path jobs at the phase points
 *   Stop reason: SCW_STOP_REASON, a site changed, a queue unreadable or a drain timed out.
 *   Status: scw_status, one line for the phase and its diagnostics (phase=, xform=, delay=, steer=, us=,
 *   max=, rqw=); tests parse its keys. */

/* ---- X4 facts and the hooks' state ---- */

#define SCW_STOP_REASON 199u
#define SCW_ENTRY 0xec0cb0u
#define SCW_RESUME 0xec0cb7u
#define SCW_SIZE 256u
#define SCW_SHA "814c2328b986198ce9699f0dba5ad127a2be2813789eb7cd1e0cbcfc86d5f8bc"
#define SCW_INDEX 0x70u
#define SCW_RUNTIME 0x28u
#define SCW_PAGE_ANCHOR 0xec0000u
#define SCW_STUB 0x00u
#define SCW_TRAMP 0x20u
#define SCW_XFORM_STUB 0x40u /* + 0x20 per site */
#define SCW_STEER_STUB 0x80u /* STEER_PHASE (below): the steering path job's entry */
#define SCW_STEER_TRAMP 0xa0u
#define SCW_CODE 0xc0u
/* Both entries (the route request's 0xec0cb0 and the steering path job's 0xecc6f0) begin with these seven bytes. */
static const unsigned char scw_original[7] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08};
typedef uint64_t (*scw_fn)(void *, void *, void *, void *);
typedef void (*scw_steer_fn)(void *);
/* The hook: installed at arming on the UI thread, restored by the gate thread; scw_any is read by the gate's
 * copy helpers on any thread. */
static int scw_installed, scw_restored;
static unsigned char *scw_page;
static volatile LONG scw_any;
/* Set by gate_step around the gated frame's original FrameTick (core/gate.c): inside it, and the frame's
 * start (QPC). */
static volatile LONG scw_frame_open;
static volatile LONG64 scw_frame_qpc;
static LONG64 scw_qpc_hz;

/* ---- The phase: facts and state ---- */

/* The calculator's two queues: each pops a job under its lock, runs it, publishes it, and only then takes it
 * off the count. A held job past SCW_PHASE_WAIT_MS runs anyway; a drain past SCW_DRAIN_MS stops the gate. */
#define SCW_QUEUE_LOCK 0x3d74910u
#define SCW_QUEUE_COUNT 0x3d74980u
#define SCW_STEER_ENTRY 0xecc6f0u
#define SCW_STEER_RESUME 0xecc6f7u
#define SCW_STEER_SHA "04b4281ce2924529b63dd2a65012ab45dfcbc4c5a9b843994bcb2eb86484c713"
#define SCW_STEER_LOCK 0x3d74998u
#define SCW_STEER_COUNT 0x3d74a08u
#define SCW_PHASE_WAIT_MS 10000u
#define SCW_DRAIN_MS 5000u
/* The phase: on, its event (the main thread sets it while it drains), the bounds, the status's counts. */
static int scw_phase_on;
static HANDLE scw_phase_event;
static DWORD scw_drain_ms = SCW_DRAIN_MS, scw_hold_ms = SCW_PHASE_WAIT_MS; /* tests: shorter */
static volatile LONG64 scw_phase_drains, scw_phase_jobs, scw_phase_held, scw_phase_timeouts, scw_phase_max_us;
static volatile LONG64 scw_steer_calls, scw_steer_held;
/* The route queue's lock and count, the steering queue's: set at the install (tests: their own). */
static CRITICAL_SECTION *scw_queue_lock, *scw_steer_lock;
static const uint64_t *scw_queue_at, *scw_steer_at;

/* ---- The passengers' state and functions ---- */

/* The passengers' state, read by the hooks, the drain and the status (diagnostics/watches/
 * spline_calc_watch.h arms them): the SPLINE_CALC window, the hooks' counts and stage; the route queue
 * watch's deques, window and counts, the calculator's wait and the drain's sums; the transform sites. */
static uint64_t scw_from, scw_to;
static volatile LONG64 scw_calls, scw_in_frame_calls, scw_rows, scw_dropped, scw_failures;
static const char *scw_stage = "idle";
#define SCW_ROUTE_DEQUE 0x3d74968u
#define SCW_STEER_DEQUE 0x3d749f0u
/* The two deques' four words: set at the install (tests: their own). */
static const uint64_t *scw_route_deque, *scw_steer_deque;
static uint64_t rqw_from, rqw_to;
static volatile LONG64 rqw_rows;
static volatile LONG scw_parked; /* the calculator waits in a hook: 1 a route, 2 a steering job */
static volatile LONG scw_point = 9; /* the phase point being drained (0, 1), 9 none */
/* The drain in progress: the calculator writes them while the main thread waits, read after the drain. */
static volatile LONG64 scw_d_route_n, scw_d_steer_n, scw_d_route_us, scw_d_steer_us, scw_d_route_max,
        scw_d_steer_max;
static uint64_t scw_d_xh;
static volatile LONG64 scw_route_us_sum, scw_steer_us_sum, scw_route_us_max, scw_steer_us_max;
#define SCW_LIST_KEYS 24u
#define SCW_XFORM_FN 0x3dde10u
#define SCW_BOUNDS_GETTER 0x7eb460u
#define SCW_XFORM_SITES 2u
static const unsigned scw_xform_sites[SCW_XFORM_SITES] = {0xec13dbu, 0xec1ebdu};
typedef uint64_t (*scw_xform_fn)(void *, void *, void *, uint64_t, uint64_t, uint64_t);
static int scw_xform_on;
static volatile LONG64 scw_xform_rows;
static uint64_t scw_cur_key;
static uint32_t scw_cur_index; /* the request the calculator runs (one worker) */
/* The passengers' functions, in diagnostics/watches/spline_calc_watch.h. */
static int scw_deque_snap_list(CRITICAL_SECTION *lock, const uint64_t *deque, int steer, uint64_t *count,
                               uint64_t *hash, char *list);
static int scw_deque_snap(CRITICAL_SECTION *lock, const uint64_t *deque, int steer, uint64_t *count,
                          uint64_t *hash);
static int rqw_row(char *out, size_t capacity, uint64_t tick, unsigned point, uint64_t routes, uint64_t steer,
                   long parked, uint64_t rh, uint64_t sh, long long ran_r, long long ran_s, uint64_t xh,
                   uint64_t left_r, uint64_t left_s, long long us_r, long long us_s, long long max_r,
                   long long max_s, long long drain_us, const char *rk, const char *sk);
static void scw_append(const char *row, int n);
static int rqw_job_row(char *out, size_t capacity, uint64_t tick, long point, int steer, uint64_t key,
                       long long us, double distance, double radius);
static long long scw_us_since_frame(void);
static void scw_flush(void);
static int scw_row(char *out, size_t capacity, uint64_t tick_in, int open_in, long long us_in,
                   uint64_t tick_out, int open_out, long long us_out, unsigned long thread, uint32_t index,
                   uint64_t key);
static const void *scw_xform_hook(unsigned i);

/* ---- Job timing (the status sums it) ---- */

/* FNV-1a over size bytes. */
static uint64_t scw_fnv(uint64_t hash, const void *data, size_t size) {
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < size; i++) {
        hash ^= p[i];
        hash *= 0x100000001b3ULL;
    }
    return hash;
}
#define SCW_FNV_BASIS 0xcbf29ce484222325ULL
/* A route request's key: its +0x28 runtime ID as a portable key and its +0x70 index. 0 unreadable. */
static uint64_t scw_route_key(const void *request) {
    uint64_t runtime = 0;
    uint32_t index = 0;
    if (!request || !read_local((const unsigned char *)request + SCW_RUNTIME, &runtime, 8) ||
        !read_local((const unsigned char *)request + SCW_INDEX, &index, 4)) {
        return 0;
    }
    const uint64_t portable = runtime ? world_identity_portable(runtime) : 0;
    return scw_fnv(scw_fnv(SCW_FNV_BASIS, &portable, 8), &index, 4);
}
/* A steering job's key: its inputs. 0 unreadable. */
static uint64_t scw_steer_key(const void *job) {
    unsigned char in[0x20], r[5];
    if (!job || !read_local((const unsigned char *)job + 0x10, in, 0x20) ||
        !read_local((const unsigned char *)job + 0x50, r, 5)) {
        return 0;
    }
    /* x, y, z of each point (the w lanes are copies, not inputs), the radius and the flag */
    return scw_fnv(scw_fnv(scw_fnv(SCW_FNV_BASIS, in, 12), in + 0x10, 12), r, 5);
}
/* A steering job's two points' distance and its radius (the row's model inputs); 0 unreadable. */
static int scw_steer_shape(const void *job, double *distance, double *radius) {
    float a[3], b[3], r;
    if (!job || !read_local((const unsigned char *)job + 0x10, a, 12) ||
        !read_local((const unsigned char *)job + 0x20, b, 12) ||
        !read_local((const unsigned char *)job + 0x50, &r, 4)) {
        return 0;
    }
    const double dx = (double)b[0] - a[0], dy = (double)b[1] - a[1], dz = (double)b[2] - a[2];
    *distance = sqrt(dx * dx + dy * dy + dz * dz);
    *radius = r;
    return 1;
}
/* A job's time and key, in the hook after the original (the calculator thread). */
static void scw_job_done(int steer, uint64_t key, LONG64 us) {
    if (us < 0) {
        us = 0;
    }
    InterlockedAdd64(steer ? &scw_d_steer_n : &scw_d_route_n, 1);
    InterlockedAdd64(steer ? &scw_d_steer_us : &scw_d_route_us, us);
    volatile LONG64 *dm = steer ? &scw_d_steer_max : &scw_d_route_max,
                    *tm = steer ? &scw_steer_us_max : &scw_route_us_max;
    if (us > *dm) {
        *dm = us;
    }
    if (us > *tm) {
        *tm = us;
    }
    InterlockedAdd64(steer ? &scw_steer_us_sum : &scw_route_us_sum, us);
    const unsigned char kind = (unsigned char)steer;
    scw_d_xh = scw_fnv(scw_fnv(scw_d_xh, &kind, 1), &key, 8);
}

/* ---- The phase: drain and hold ---- */

/* Both queues' counts under X4's own locks: 1 when read. */
static int scw_queue_count(uint64_t *count) {
    if (!scw_queue_lock || !scw_queue_at || !scw_steer_lock || !scw_steer_at) {
        return 0;
    }
    uint64_t routes = 0, jobs = 0;
    EnterCriticalSection(scw_queue_lock);
    int ok = read_local(scw_queue_at, &routes, 8);
    LeaveCriticalSection(scw_queue_lock);
    EnterCriticalSection(scw_steer_lock);
    ok = ok && read_local(scw_steer_at, &jobs, 8);
    LeaveCriticalSection(scw_steer_lock);
    *count = routes + jobs;
    return ok;
}
/* The main thread at a phase point (0 before the pass's release, 1 after its join): let the calculator run
 * until its queues are empty. 0: unreadable or timed out (stop). */
static int scw_phase_drain(unsigned point) {
    if (!scw_phase_on || !scw_phase_event) {
        return 1;
    }
    uint64_t count = 0;
    if (!scw_queue_count(&count)) {
        scw_stage = "phase_queue";
        InterlockedIncrement64(&scw_failures);
        return 0;
    }
    if (!count) {
        return 1;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const uint64_t tick = stats.issued;
    const int watch = rqw_to && tick >= rqw_from && tick <= rqw_to;
    uint64_t routes = 0, steer = 0, rh = 0, sh = 0;
    long parked = 0;
    char rk[9 * SCW_LIST_KEYS + 2], sk[9 * SCW_LIST_KEYS + 2];
    rk[0] = sk[0] = 0;
    if (watch) {
        parked = InterlockedCompareExchange(&scw_parked, 0, 0);
        if (!scw_deque_snap_list(scw_queue_lock, scw_route_deque, 0, &routes, &rh, rk) ||
            !scw_deque_snap_list(scw_steer_lock, scw_steer_deque, 1, &steer, &sh, sk)) {
            scw_stage = "queue_snap";
            InterlockedIncrement64(&scw_failures);
            return 0;
        }
    }
    scw_d_route_n = scw_d_steer_n = scw_d_route_us = scw_d_steer_us = scw_d_route_max = scw_d_steer_max = 0;
    scw_d_xh = SCW_FNV_BASIS;
    const LONG64 before = InterlockedCompareExchange64(&scw_calls, 0, 0) +
                          InterlockedCompareExchange64(&scw_steer_calls, 0, 0);
    InterlockedIncrement64(&scw_phase_drains);
    InterlockedExchange(&scw_point, (LONG)point);
    SetEvent(scw_phase_event);
    const DWORD start = GetTickCount();
    for (;;) {
        if (!scw_queue_count(&count)) {
            ResetEvent(scw_phase_event);
            scw_stage = "phase_queue";
            InterlockedIncrement64(&scw_failures);
            return 0;
        }
        if (!count) {
            break;
        }
        if (GetTickCount() - start > scw_drain_ms) {
            ResetEvent(scw_phase_event);
            scw_stage = "phase_drain_timeout";
            InterlockedIncrement64(&scw_failures);
            return 0;
        }
        SwitchToThread();
    }
    ResetEvent(scw_phase_event);
    InterlockedExchange(&scw_point, 9);
    QueryPerformanceCounter(&t1);
    InterlockedAdd64(&scw_phase_jobs, InterlockedCompareExchange64(&scw_calls, 0, 0) +
                                              InterlockedCompareExchange64(&scw_steer_calls, 0, 0) - before);
    const LONG64 us = scw_qpc_hz ? (t1.QuadPart - t0.QuadPart) * 1000000 / scw_qpc_hz : 0;
    if (us > scw_phase_max_us) {
        scw_phase_max_us = us;
    }
    if (watch) {
        uint64_t left_r = 0, left_s = 0, ignored = 0;
        scw_deque_snap(scw_queue_lock, scw_route_deque, 0, &left_r, &ignored);
        scw_deque_snap(scw_steer_lock, scw_steer_deque, 1, &left_s, &ignored);
        char row[1000];
        const int n = rqw_row(row, sizeof(row), tick, point, routes, steer, parked, rh, sh,
                              (long long)scw_d_route_n, (long long)scw_d_steer_n, scw_d_xh, left_r, left_s,
                              (long long)scw_d_route_us, (long long)scw_d_steer_us,
                              (long long)scw_d_route_max, (long long)scw_d_steer_max, (long long)us, rk, sk);
        if (n) {
            scw_append(row, n);
            InterlockedIncrement64(&rqw_rows);
        } else {
            InterlockedIncrement64(&scw_dropped);
        }
    }
    return 1;
}
/* The calculator's entry while the phase is on: wait for it to open (bounded).
 * kind: 1 a route, 2 a steering job (parked). */
static void scw_phase_hold(long kind) {
    if (!scw_phase_on || !scw_phase_event || WaitForSingleObject(scw_phase_event, 0) == WAIT_OBJECT_0) {
        return;
    }
    InterlockedIncrement64(&scw_phase_held);
    InterlockedExchange(&scw_parked, kind);
    if (WaitForSingleObject(scw_phase_event, scw_hold_ms) != WAIT_OBJECT_0) {
        InterlockedIncrement64(&scw_phase_timeouts); /* no frame for that long: it runs, counted */
    }
    InterlockedExchange(&scw_parked, 0);
}

/* ---- The test delay (test only) ---- */

/* native_gate_spline_calc_delay = {slot, ms}, that client alone: the worker sleeps ms at the entry of every
 * job, before the phase's hold, as a worker does that a busy PC keeps from its processor. */
#define SCW_DELAY_MAX_MS 200u
static volatile LONG scw_delay_ms;
static volatile LONG64 scw_delayed;
static void scw_delay_wait(void) {
    const LONG ms = InterlockedCompareExchange(&scw_delay_ms, 0, 0);
    if (ms > 0) {
        InterlockedIncrement64(&scw_delayed);
        Sleep((DWORD)ms);
    }
}

/* ---- The hooks, with the diagnostics' calls ---- */

/* The route request's entry: the delay, the phase's hold, then X4's job, timed and rowed when armed. */
static __attribute__((noinline)) uint64_t scw_hook(void *request, void *a2, void *a3, void *a4) {
    scw_delay_wait(); /* SPLINE_CALC_DELAY (test only): a starved worker */
    scw_phase_hold(1); /* SPLINE_PHASE: only inside a phase */
    InterlockedIncrement64(&scw_calls);
    const uint64_t tick_in = stats.issued;
    const int open_in = InterlockedCompareExchange(&scw_frame_open, 0, 0) != 0;
    const long long us_in = scw_us_since_frame();
    if (open_in) {
        InterlockedIncrement64(&scw_in_frame_calls);
    }
    uint32_t index = 0;
    uint64_t runtime = 0;
    if (request) {
        memcpy(&index, (const unsigned char *)request + SCW_INDEX, 4);
        memcpy(&runtime, (const unsigned char *)request + SCW_RUNTIME, 8);
    } /* the original reads them next */
    if (scw_xform_on && scw_to && tick_in >= scw_from && tick_in <= scw_to) {
        scw_cur_key = runtime ? world_identity_portable(runtime) : 0;
        scw_cur_index = index;
    }
    const uint64_t key = rqw_to ? scw_route_key(request) : 0;
    LARGE_INTEGER j0, j1;
    QueryPerformanceCounter(&j0);
    const uint64_t result = ((scw_fn)(void *)(scw_page + SCW_TRAMP))(request, a2, a3, a4);
    QueryPerformanceCounter(&j1);
    const LONG64 job_us = scw_qpc_hz ? (LONG64)((j1.QuadPart - j0.QuadPart) * 1000000 / scw_qpc_hz) : 0;
    scw_job_done(0, key, job_us);
    if (rqw_to && tick_in >= rqw_from && tick_in <= rqw_to) {
        char jr[200];
        const int jn = rqw_job_row(jr, sizeof(jr), tick_in, InterlockedCompareExchange(&scw_point, 0, 0), 0,
                                   key, (long long)job_us, 0, 0);
        if (jn) {
            scw_append(jr, jn);
        } else {
            InterlockedIncrement64(&scw_dropped);
        }
    }
    const uint64_t tick_out = stats.issued;
    const int open_out = InterlockedCompareExchange(&scw_frame_open, 0, 0) != 0;
    const long long us_out = scw_us_since_frame();
    if (scw_to && tick_in >= scw_from && tick_in <= scw_to) {
        char row[320];
        const uint64_t key = runtime ? world_identity_portable(runtime) : 0;
        const int n = scw_row(row, sizeof(row), tick_in, open_in, us_in, tick_out, open_out, us_out,
                              (unsigned long)GetCurrentThreadId(), index, key);
        if (n) {
            scw_append(row, n);
        } else {
            InterlockedIncrement64(&scw_dropped);
        }
    }
    return result;
}
/* STEER_PHASE: the steering path job's entry (one worker; the job's own code runs unchanged). */
static __attribute__((noinline)) void scw_steer_hook(void *job) {
    scw_delay_wait(); /* SPLINE_CALC_DELAY (test only): a starved worker */
    if (scw_phase_on && scw_phase_event && WaitForSingleObject(scw_phase_event, 0) != WAIT_OBJECT_0) {
        InterlockedIncrement64(&scw_steer_held);
    }
    scw_phase_hold(2);
    InterlockedIncrement64(&scw_steer_calls);
    const uint64_t key = rqw_to ? scw_steer_key(job) : 0; /* its inputs, before the job writes its result */
    double distance = 0, radius = 0;
    const uint64_t tick = stats.issued;
    const int watch = rqw_to && tick >= rqw_from && tick <= rqw_to;
    if (watch && !scw_steer_shape(job, &distance, &radius)) {
        distance = radius = -1;
    }
    LARGE_INTEGER j0, j1;
    QueryPerformanceCounter(&j0);
    ((scw_steer_fn)(void *)(scw_page + SCW_STEER_TRAMP))(job);
    QueryPerformanceCounter(&j1);
    const LONG64 job_us = scw_qpc_hz ? (LONG64)((j1.QuadPart - j0.QuadPart) * 1000000 / scw_qpc_hz) : 0;
    scw_job_done(1, key, job_us);
    if (watch) {
        char jr[200];
        const int jn = rqw_job_row(jr, sizeof(jr), tick, InterlockedCompareExchange(&scw_point, 0, 0), 1, key,
                                   (long long)job_us, distance, radius);
        if (jn) {
            scw_append(jr, jn);
        } else {
            InterlockedIncrement64(&scw_dropped);
        }
    }
}

/* ---- The page, the entries and the transform sites (determinism/flight/safe_pos_order.h's scheme) ---- */

/* The page's code: each entry's stub and trampoline, the two transform stubs. */
static void scw_code(unsigned char out[SCW_CODE]) {
    memset(out, 0xcc, SCW_CODE);
    spo_jump_to(out + SCW_STUB, (const void *)scw_hook);
    memcpy(out + SCW_TRAMP, scw_original, 7);
    spo_jump_to(out + SCW_TRAMP + 7, (const void *)(X4P(SCW_RESUME)));
    for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
        spo_jump_to(out + SCW_XFORM_STUB + 0x20u * i, scw_xform_hook(i));
    }
    spo_jump_to(out + SCW_STEER_STUB, (const void *)scw_steer_hook);
    memcpy(out + SCW_STEER_TRAMP, scw_original, 7);
    spo_jump_to(out + SCW_STEER_TRAMP + 7, (const void *)(X4P(SCW_STEER_RESUME)));
}
static int scw_reach_one(const unsigned char *page, unsigned stub, unsigned entry) {
    const intptr_t d = (intptr_t)(page + stub) - (intptr_t)(X4P(entry) + 5);
    return d > INT32_MIN + 0x2000 && d < INT32_MAX - 0x2000;
}
static int scw_reach(const unsigned char *page) {
    return scw_reach_one(page, SCW_STUB, SCW_ENTRY) && scw_reach_one(page, SCW_STEER_STUB, SCW_STEER_ENTRY);
}
static unsigned char *scw_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(SCW_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (scw_reach(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int scw_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(scw_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(scw_page, 0xcc, 0x1000);
    scw_code(scw_page);
    if (!VirtualProtect(scw_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), scw_page, 0x1000);
    return 1;
}
static int scw_page_ok(void) {
    unsigned char want[SCW_CODE];
    if (!scw_page) {
        return 0;
    }
    scw_code(want);
    return !memcmp(scw_page, want, SCW_CODE);
}
/* An entry's seven bytes while installed: jmp rel32 to its stub, two int3. */
#define SCW_ENTRIES 2u
static const unsigned scw_entries[SCW_ENTRIES] = {SCW_ENTRY, SCW_STEER_ENTRY},
                      scw_stubs[SCW_ENTRIES] = {SCW_STUB, SCW_STEER_STUB};
static void scw_patch_bytes_at(unsigned i, unsigned char out[7]) {
    const int32_t rel = (int32_t)((intptr_t)(scw_page + scw_stubs[i]) - (intptr_t)(X4P(scw_entries[i]) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
    out[5] = 0xcc;
    out[6] = 0xcc;
}
/* One entry: 0 the original, 1 ours, -1 anything else. */
static int scw_entry_state(unsigned i) {
    unsigned char now[7], ours[7];
    memcpy(now, (const void *)(X4P(scw_entries[i])), 7);
    if (!memcmp(now, scw_original, 7)) {
        return 0;
    }
    if (scw_page && scw_reach(scw_page)) {
        scw_patch_bytes_at(i, ours);
        if (!memcmp(now, ours, 7)) {
            return 1;
        }
    }
    return -1;
}
/* Both entries: 0 both original, 1 both ours, -1 anything else (one of each too). */
static int scw_state(void) {
    const int a = scw_entry_state(0), b = scw_entry_state(1);
    return a == b ? a : -1;
}
/* The calculator loop as the phase reads it: the route queue's lock it pops under, its call of the route
 * entry, the publication, and only then the count's decrement. */
static int scw_loop_pins(void) {
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    unsigned char a[7],b[5],c[6],e[8];int32_t d1,d2,d3;
    if(!read_local(X4P(0x1099722),a,7) || !read_local(X4P(0x109976c),b,5) || !read_local(X4P(0x1099792),c,6) || !read_local(X4P(0x10997b3),e,8)) return 0;
    memcpy(&d1,a+3,4);memcpy(&d2,b+1,4);memcpy(&d3,e+3,4);
    static const unsigned char lea[3]={0x48,0x8d,0x0d},xchg[6]={0x87,0x83,0xa8,0x00,0x00,0x00},sub[3]={0x48,0x83,0x2d};
    return !memcmp(a,lea,3) && X4REL(0x1099729u,d1)==SCW_QUEUE_LOCK && b[0]==0xe8 && X4REL(0x1099771u,d2)==SCW_ENTRY &&
          // clang-format on
          !memcmp(c, xchg, 6) && !memcmp(e, sub, 3) && e[7] == 1 && X4REL(0x10997bbu, d3) == SCW_QUEUE_COUNT;
}
/* The same loop's steering part: the lock it takes the front job under, its call of the steering entry, the
 * publication, and only then the count's decrement. */
static int scw_steer_loop_pins(void) {
    unsigned char a[7], b[5], c[3], e[8];
    int32_t d1, d2, d3;
    if (!read_local(X4P(0x1099807), a, 7) || !read_local(X4P(0x1099851), b, 5) ||
        !read_local(X4P(0x109985b), c, 3) || !read_local(X4P(0x109986b), e, 8)) {
        return 0;
    }
    memcpy(&d1, a + 3, 4);
    memcpy(&d2, b + 1, 4);
    memcpy(&d3, e + 3, 4);
    static const unsigned char lea[3] = {0x48, 0x8d, 0x0d}, xchg[3] = {0x87, 0x43, 0x58},
                               sub[3] = {0x48, 0x83, 0x2d};
    return !memcmp(a, lea, 3) && X4REL(0x109980eu, d1) == SCW_STEER_LOCK && b[0] == 0xe8 &&
           X4REL(0x1099856u, d2) == SCW_STEER_ENTRY && !memcmp(c, xchg, 3) && !memcmp(e, sub, 3) &&
           e[7] == 1 && X4REL(0x1099873u, d3) == SCW_STEER_COUNT;
}
/* Both entries' functions and both loop parts are X4's own. */
static int scw_pins(void) {
    static unsigned char body[SCW_SIZE];
    if (!read_local(X4P(SCW_ENTRY), body, SCW_SIZE) || !hash_ok(body, SCW_SIZE, SCW_SHA) ||
        memcmp(body, scw_original, 7) || !scw_loop_pins()) {
        return 0;
    }
    return read_local(X4P(SCW_STEER_ENTRY), body, SCW_SIZE) && hash_ok(body, SCW_SIZE, SCW_STEER_SHA) &&
           !memcmp(body, scw_original, 7) && scw_steer_loop_pins();
}
/* The transform sites' rel32: the original (to 0x3dde10) and ours (to the site's stub). */
static int32_t scw_xform_rel(unsigned i, const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(scw_xform_sites[i]) + 5));
}
static int scw_xform_state(unsigned i) {
    unsigned char now[5];
    memcpy(now, (const void *)(X4P(scw_xform_sites[i])), 5);
    if (now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == scw_xform_rel(i, X4P(SCW_XFORM_FN))) {
        return 0;
    }
    if (scw_page && d == scw_xform_rel(i, scw_page + SCW_XFORM_STUB + 0x20u * i)) {
        return 1;
    }
    return -1;
}
static int scw_xform_pins(void) {
    for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
        unsigned char now[5];
        int32_t d;
        if (!read_local(X4P(scw_xform_sites[i]), now, 5) || now[0] != 0xe8) {
            return 0;
        }
        memcpy(&d, now + 1, 4);
        if (d != scw_xform_rel(i, X4P(SCW_XFORM_FN))) {
            return 0;
        }
    }
    return 1;
}
static int scw_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&scw_any || !image || !source || !bytes) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source;
    for (unsigned k = 0; k < SCW_ENTRIES; k++) {
        const uintptr_t lo = (uintptr_t)(X4P(scw_entries[k])), hi = lo + 7;
        if (a < hi && a + bytes > lo) {
            return 1;
        }
    }
    if (scw_xform_on) {
        for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
            const uintptr_t s = (uintptr_t)(X4P(scw_xform_sites[i]) + 1);
            if (a < s + 4 && a + bytes > s) {
                return 1;
            }
        }
    }
    return 0;
}
static void scw_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!scw_overlaps(source, bytes)) {
        return;
    }
    const uintptr_t a = (uintptr_t)source;
    for (unsigned k = 0; k < SCW_ENTRIES; k++) {
        const uintptr_t lo = (uintptr_t)(X4P(scw_entries[k]));
        for (unsigned i = 0; i < 7; i++) {
            if (lo + i >= a && lo + i < a + bytes) {
                ((unsigned char *)copy)[lo + i - a] = scw_original[i];
            }
        }
    }
    if (scw_xform_on) {
        for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
            const uintptr_t s = (uintptr_t)(X4P(scw_xform_sites[i]) + 1);
            const int32_t d = scw_xform_rel(i, X4P(SCW_XFORM_FN));
            unsigned char o[4];
            memcpy(o, &d, 4);
            for (unsigned k = 0; k < 4; k++) {
                if (s + k >= a && s + k < a + bytes) {
                    ((unsigned char *)copy)[s + k - a] = o[k];
                }
            }
        }
    }
}
/* Both sites to ours (install) or back, every other thread suspended; all or none. */
static int scw_xform_switch(int install) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        unsigned done = 0;
        int ok = 1;
        for (unsigned i = 0; i < SCW_XFORM_SITES && ok; i++) {
            const int32_t orig = scw_xform_rel(i, X4P(SCW_XFORM_FN)),
                          ours = scw_xform_rel(i, scw_page + SCW_XFORM_STUB + 0x20u * i);
            unsigned char e[4], v[4];
            memcpy(e, install ? &orig : &ours, 4);
            memcpy(v, install ? &ours : &orig, 4);
            if (view_cas_bytes(scw_xform_sites[i] + 1, e, v, 4)) {
                done |= 1u << i;
            } else {
                ok = 0;
            }
        }
        if (!ok) {
            for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
                if (done & (1u << i)) { /* undo */
                    const int32_t orig = scw_xform_rel(i, X4P(SCW_XFORM_FN)),
                                  ours = scw_xform_rel(i, scw_page + SCW_XFORM_STUB + 0x20u * i);
                    unsigned char e[4], v[4];
                    memcpy(e, install ? &ours : &orig, 4);
                    memcpy(v, install ? &orig : &ours, 4);
                    view_cas_bytes(scw_xform_sites[i] + 1, e, v, 4);
                }
            }
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int scw_window_clear(void) {
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[i], &c)) {
            return 0;
        }
        for (unsigned k = 0; k < SCW_ENTRIES; k++) {
            const uintptr_t entry = (uintptr_t)(X4P(scw_entries[k]));
            if (c.Rip > entry && c.Rip < entry + 7) {
                return 0;
            }
        }
    }
    return 1;
}
/* Both entries to ours (install) or back, every other thread suspended; all or none. */
static int scw_switch(int install) {
    if (install) {
        InterlockedExchange(&scw_any, 1);
    }
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        if (!scw_window_clear()) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        unsigned done = 0;
        int ok = 1;
        for (unsigned k = 0; k < SCW_ENTRIES && ok; k++) {
            unsigned char ours[7];
            scw_patch_bytes_at(k, ours);
            if (view_cas_bytes(scw_entries[k], install ? scw_original : ours, install ? ours : scw_original,
                               7)) {
                done |= 1u << k;
            } else {
                ok = 0;
            }
        }
        if (!ok) {
            for (unsigned k = 0; k < SCW_ENTRIES; k++) {
                if (done & (1u << k)) { /* undo */
                    unsigned char ours[7];
                    scw_patch_bytes_at(k, ours);
                    view_cas_bytes(scw_entries[k], install ? ours : scw_original,
                                   install ? scw_original : ours, 7);
                }
            }
        }
        pmath_thaw();
        if (ok != install) {
            InterlockedExchange(&scw_any, 0);
        }
        return ok;
    }
    if (install) {
        InterlockedExchange(&scw_any, 0);
    }
    return 0;
}
static int scw_owned(void); /* below */
/* The entry hook, shared by the rows and the phase: UI thread, before the first admitted frame. */
static int scw_install(void) {
    if (scw_installed) {
        return scw_owned();
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        scw_stage = "state";
        return 0;
    }
    if (!scw_pins()) {
        scw_stage = "pins";
        return 0;
    }
    if (scw_state() != 0) {
        scw_stage = "entry";
        return 0;
    }
    {
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        scw_qpc_hz = hz.QuadPart;
    }
    scw_queue_lock = (CRITICAL_SECTION *)(X4P(SCW_QUEUE_LOCK));
    scw_queue_at = (const uint64_t *)(X4P(SCW_QUEUE_COUNT));
    scw_steer_lock = (CRITICAL_SECTION *)(X4P(SCW_STEER_LOCK));
    scw_steer_at = (const uint64_t *)(X4P(SCW_STEER_COUNT));
    scw_route_deque = (const uint64_t *)(X4P(SCW_ROUTE_DEQUE));
    scw_steer_deque = (const uint64_t *)(X4P(SCW_STEER_DEQUE));
    if (!scw_page) {
        scw_page = scw_alloc_page();
    }
    if (!scw_page || !scw_write_page() || !scw_page_ok()) {
        scw_stage = "page";
        return 0;
    }
    scw_calls = scw_in_frame_calls = scw_rows = scw_dropped = scw_failures = 0;
    scw_restored = 0;
    if (!scw_switch(1)) {
        scw_stage = "busy";
        return 0;
    }
    scw_installed = 1;
    scw_stage = "armed";
    return 1;
}

/* ---- Arming the phase; ownership ---- */

/* gate.spline_phase(1): the calculator at the frame's phase points only (repeatable, as the setup's repeat
 * needs). */
static int scw_phase_arm(void) {
    if (scw_phase_on) {
        return scw_owned();
    }
    if (!scw_phase_event) {
        scw_phase_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    }
    if (!scw_phase_event) {
        scw_stage = "phase_event";
        return 0;
    }
    if (!scw_install()) {
        return 0;
    }
    scw_phase_drains = scw_phase_jobs = scw_phase_held = scw_phase_timeouts = scw_phase_max_us = 0;
    scw_steer_calls = scw_steer_held = 0;
    scw_phase_on = 1;
    return 1;
}
static int scw_owned(void) {
    if (!scw_installed) {
        return 1;
    }
    if (scw_state() != 1 || !scw_page_ok()) {
        return 0;
    }
    for (unsigned i = 0; scw_xform_on && i < SCW_XFORM_SITES; i++) {
        if (scw_xform_state(i) != 1) {
            return 0;
        }
    }
    return 1;
}

/* ---- Check, restore, status (the status covers every user) ---- */

/* Every gate tick: the rows flushed; 0 (stop 199) when a site or the page changed, or a drain failed. */
static int scw_check(void) {
    scw_flush();
    if (InterlockedCompareExchange64(&scw_failures, 0, 0)) {
        return 0;
    }
    if (!scw_owned()) {
        scw_stage = "site_changed";
        InterlockedIncrement64(&scw_failures);
        return 0;
    }
    return 1;
}
/* At the stop: the phase opens, a held calculator runs on, X4's bytes back. */
static void scw_restore(void) {
    if (scw_phase_on) {
        scw_phase_on = 0;
        if (scw_phase_event) {
            SetEvent(scw_phase_event);
        }
    } /* a held calculator runs on */
    InterlockedExchange(&scw_delay_ms, 0);
    if (!scw_installed) {
        return;
    }
    if (scw_xform_on) {
        int ours = 1;
        for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
            if (scw_xform_state(i) != 1) {
                ours = 0;
            }
        }
        if (!ours) {
            scw_stage = "restore_foreign";
            return;
        }
        if (!scw_xform_switch(0)) {
            scw_stage = "restore_busy";
            return;
        }
        scw_xform_on = 0;
    }
    if (scw_state() != 1) {
        scw_stage = "restore_foreign";
        return;
    }
    if (scw_switch(0)) {
        scw_installed = 0;
        scw_restored = 1;
        scw_stage = "restored";
        scw_flush();
    } else {
        scw_stage = "restore_busy";
    }
}
static int scw_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", scw_installed);
    status_int(&row, "restored", scw_restored);
    status_text(&row, "stage", scw_stage);
    status_key(&row, "window");
    status_append_u64(&row, scw_from);
    status_append_text(&row, ":");
    status_append_u64(&row, scw_to);
    status_i64(&row, "calls", scw_calls);
    status_i64(&row, "in_frame", scw_in_frame_calls);
    status_i64(&row, "rows", scw_rows);
    status_i64(&row, "dropped", scw_dropped);
    status_i64(&row, "failures", scw_failures);
    status_key(&row, "phase");
    status_append_int(&row, scw_phase_on);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_phase_drains);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_phase_jobs);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_phase_held);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_phase_timeouts);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_phase_max_us);
    status_key(&row, "xform");
    status_append_int(&row, scw_xform_on);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_xform_rows);
    status_key(&row, "delay");
    status_append_int(&row, scw_delay_ms);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_delayed);
    status_key(&row, "steer");
    status_append_i64(&row, scw_steer_calls);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_steer_held);
    status_key(&row, "us");
    status_append_i64(&row, scw_route_us_sum);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_steer_us_sum);
    status_key(&row, "max");
    status_append_i64(&row, scw_route_us_max);
    status_append_text(&row, ":");
    status_append_i64(&row, scw_steer_us_max);
    status_key(&row, "rqw");
    status_append_u64(&row, rqw_from);
    status_append_text(&row, ":");
    status_append_u64(&row, rqw_to);
    status_append_text(&row, ":");
    status_append_i64(&row, rqw_rows);
    return status_end(&row);
}
