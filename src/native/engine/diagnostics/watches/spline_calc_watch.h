/* Spline calc watch: the diagnostics on the spline phase's hooks (determinism/flight/spline_phase.h).
 * SPLINE_CALC rows time each route job against the gated frame; ROUTE_QUEUE and ROUTE_JOB rows list both
 * queues at each phase point and what the drain ran; SPLINE_XFORM rows record the calculator's transforms.
 * Turn on: native_gate_spline_calc_watch, native_gate_route_queue_watch = {from, to}, off by default.
 * Limits: the rows go to the crash notes; the transform rows patch two more calls while armed.
 * History: docs/native/history/spline_calc_watch.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/watches/lua/spline_calc_watch_lua.h.
 *   scw_arm(from, to)          lua_spline_calc_watch: SPLINE_CALC and SPLINE_XFORM rows to the crash notes
 *   rqw_arm(from, to)          lua_route_queue_watch: ROUTE_QUEUE and ROUTE_JOB rows (needs the phase)
 *   scw_delay_arm(ms)          lua_spline_calc_delay: test only, the worker sleeps at every job
 *   scw_xform_hook0/1          called by X4 through the two patched transform calls (rows armed only)
 *   scw_append, scw_flush, scw_row, rqw_row, rqw_job_row, the keys and deque snapshots
 *                              the phase's hooks, drain, check and restore (spline_phase.h) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_spline_calc_watch    diagnostic, off: {from, to}, SPLINE_CALC and SPLINE_XFORM rows
 *   native_gate_route_queue_watch    diagnostic, off: {from, to}, ROUTE_QUEUE and ROUTE_JOB rows
 *   native_gate_spline_calc_delay    test only, off: {slot, ms}, that client's worker sleeps ms at each job
 *   Status: spline_phase.h's scw_status covers these too. The rows go to the crash notes. */

/* The hooks and the phase these ride on. */
#include "determinism/flight/spline_phase.h"

/* ---- The rows' buffer ---- */

/* The SPLINE_CALC rows (diagnostic): the window, the buffer under scw_lock (the calculator appends, the gate
 * tick flushes to the crash notes), the counts. */
#define SCW_CAP ((size_t)8 << 20)
static void (*scw_sink)(const char *, int);
static SRWLOCK scw_lock = SRWLOCK_INIT;
static char *scw_buffer;
static size_t scw_used, scw_capacity;

/* ---- The route queue watch: keys, deques, rows ---- */

/* ROUTE_QUEUE (diagnostic, with the phase): a row per phase point that finds work, with both deques in order
 * (MSVC std::deque<T*>, block size 2: map, map size, offset, size), what the calculator holds, and what the
 * drain ran; a ROUTE_JOB row per job. The job timing below is the phase's too: the status sums it. */
#define SCW_DEQUE_CAP 4096u
/* One deque in order, under its lock: its length and the hash of its items' keys, and the first
 * SCW_LIST_KEYS keys' low 32 bits as hex in list, when given. 0: unreadable. */
static int scw_deque_snap_list(CRITICAL_SECTION *lock, const uint64_t *deque, int steer, uint64_t *count,
                               uint64_t *hash, char *list);
static int scw_deque_snap(CRITICAL_SECTION *lock, const uint64_t *deque, int steer, uint64_t *count,
                          uint64_t *hash) {
    return scw_deque_snap_list(lock, deque, steer, count, hash, NULL);
}
static int scw_deque_snap_list(CRITICAL_SECTION *lock, const uint64_t *deque, int steer, uint64_t *count,
                               uint64_t *hash, char *list) {
    static void *items[SCW_DEQUE_CAP];
    *count = 0;
    *hash = SCW_FNV_BASIS;
    if (!lock || !deque) {
        return 0;
    }
    uint64_t w[4] = {0};
    int ok;
    uint64_t n = 0;
    EnterCriticalSection(lock);
    ok = read_local(deque, w, 32) &&
         (!w[3] || (w[0] && w[1] && !(w[1] & (w[1] - 1)))); /* an empty deque may have no map yet */
    for (uint64_t i = 0; ok && i < w[3] && i < SCW_DEQUE_CAP; i++) {
        const uint64_t at = w[2] + i;
        void *block = NULL;
        ok = read_local((const unsigned char *)(uintptr_t)w[0] + 8 * ((at >> 1) & (w[1] - 1)), &block, 8) &&
             block && read_local((const unsigned char *)block + 8 * (at & 1), &items[n], 8);
        if (ok) {
            n++;
        }
    }
    LeaveCriticalSection(lock);
    if (!ok) {
        return 0;
    }
    if (list) {
        list[0] = '-';
        list[1] = 0;
    }
    for (uint64_t i = 0; i < n; i++) {
        const uint64_t k = steer ? scw_steer_key(items[i]) : scw_route_key(items[i]);
        *hash = scw_fnv(*hash, &k, 8);
        if (list && i < SCW_LIST_KEYS) {
            snprintf(list + (i ? 9 * i - 1 : 0), 10, "%s%08x", i ? "," : "", (unsigned)(k & 0xffffffffu));
        }
    }
    *count = w[3];
    return 1;
}
/* One ROUTE_QUEUE row. */
static int rqw_row(char *out, size_t capacity, uint64_t tick, unsigned point, uint64_t routes, uint64_t steer,
                   long parked, uint64_t rh, uint64_t sh, long long ran_r, long long ran_s, uint64_t xh,
                   uint64_t left_r, uint64_t left_s, long long us_r, long long us_s, long long max_r,
                   long long max_s, long long drain_us, const char *rk, const char *sk) {
    status_row row = status_begin(out, capacity);
    status_word(&row, "[X4LAN]");
    status_word(&row, "NATIVE_GATE");
    status_word(&row, "ROUTE_QUEUE");
    status_u64(&row, "tick", tick);
    status_uint(&row, "point", point);
    status_u64(&row, "routes", routes);
    status_u64(&row, "steer", steer);
    status_int(&row, "parked", parked);
    status_hex64(&row, "rh", rh);
    status_hex64(&row, "sh", sh);
    status_key(&row, "ran");
    status_append_i64(&row, ran_r);
    status_append_text(&row, ":");
    status_append_i64(&row, ran_s);
    status_hex64(&row, "xh", xh);
    status_key(&row, "left");
    status_append_u64(&row, left_r);
    status_append_text(&row, ":");
    status_append_u64(&row, left_s);
    status_key(&row, "us");
    status_append_i64(&row, us_r);
    status_append_text(&row, ":");
    status_append_i64(&row, us_s);
    status_key(&row, "max");
    status_append_i64(&row, max_r);
    status_append_text(&row, ":");
    status_append_i64(&row, max_s);
    status_i64(&row, "drain_us", drain_us);
    status_text(&row, "rk", rk ? rk : "-");
    status_key(&row, "sk");
    status_append_text(&row, sk ? sk : "-");
    status_append_text(&row, "\r\n");
    return status_end(&row);
}
/* One ROUTE_JOB row; a steering job's has its distance and radius. */
static int rqw_job_row(char *out, size_t capacity, uint64_t tick, long point, int steer, uint64_t key,
                       long long us, double distance, double radius) {
    status_row row = status_begin(out, capacity);
    status_word(&row, "[X4LAN]");
    status_word(&row, "NATIVE_GATE");
    status_word(&row, "ROUTE_JOB");
    status_u64(&row, "tick", tick);
    status_int(&row, "point", point);
    status_text(&row, "kind", steer ? "1" : "0");
    status_hex64(&row, "key", key);
    status_i64(&row, "us", us);
    if (steer) {
        status_general(&row, "distance", distance, 6);
        status_general(&row, "radius", radius, 6);
    }
    status_append_text(&row, "\r\n");
    return status_end(&row);
}

/* ---- SPLINE_CALC rows ---- */

/* Microseconds since the gated frame began; -1 before the first. */
static long long scw_us_since_frame(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const LONG64 start = InterlockedCompareExchange64(&scw_frame_qpc, 0, 0);
    if (!scw_qpc_hz || !start) {
        return -1;
    }
    return (long long)((now.QuadPart - start) * 1000000 / scw_qpc_hz);
}
/* Appends a row to the buffer, which grows up to SCW_CAP; a row that does not fit counts as dropped. */
static void scw_append(const char *row, int n) {
    AcquireSRWLockExclusive(&scw_lock);
    if (scw_used + (size_t)n > scw_capacity && scw_capacity < SCW_CAP) {
        size_t want = scw_capacity ? scw_capacity * 2 : (size_t)1 << 20;
        while (want < scw_used + (size_t)n) {
            want *= 2;
        }
        char *grown = (char *)realloc(scw_buffer, want);
        if (grown) {
            scw_buffer = grown;
            scw_capacity = want;
        }
    }
    if (scw_used + (size_t)n <= scw_capacity) {
        memcpy(scw_buffer + scw_used, row, (size_t)n);
        scw_used += (size_t)n;
        InterlockedIncrement64(&scw_rows);
    } else {
        InterlockedIncrement64(&scw_dropped);
    }
    ReleaseSRWLockExclusive(&scw_lock);
}
/* The buffer to the sink (the gate tick). */
static void scw_flush(void) {
    if (!scw_sink) {
        return;
    }
    AcquireSRWLockExclusive(&scw_lock);
    if (scw_used) {
        scw_sink(scw_buffer, (int)scw_used);
        scw_used = 0;
    }
    ReleaseSRWLockExclusive(&scw_lock);
}
static int scw_row(char *out, size_t capacity, uint64_t tick_in, int open_in, long long us_in,
                   uint64_t tick_out, int open_out, long long us_out, unsigned long thread, uint32_t index,
                   uint64_t key) {
    status_row row = status_begin(out, capacity);
    status_word(&row, "[X4LAN]");
    status_word(&row, "NATIVE_GATE");
    status_word(&row, "SPLINE_CALC");
    status_u64(&row, "tick", tick_in);
    status_int(&row, "frame", open_in);
    status_i64(&row, "us", us_in);
    status_u64(&row, "tick_out", tick_out);
    status_int(&row, "frame_out", open_out);
    status_i64(&row, "us_out", us_out);
    status_uint(&row, "thread", thread);
    status_uint(&row, "index", index);
    status_key(&row, "key");
    status_append_hex64(&row, key);
    status_append_text(&row, "\r\n");
    return status_end(&row);
}

/* ---- SPLINE_XFORM rows ---- */

/* While the window is armed, the calculator's two calls of the transform function go through our page: a row
 * per call in the window with the request, the component and the space as portable keys and the result raw.
 * For a station the row adds its bounds struct and box (read only). Patched with every other thread
 * suspended, owned and restored with the entry. */
static int scw_xform_row(char *out, size_t capacity, uint64_t tick, unsigned site, uint64_t request,
                         uint32_t index, uint64_t key, uint64_t space, const unsigned char m[0x40],
                         const unsigned char *bounds) {
    char hex[0x81], bh[2 * 0x60 + 1];
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 0x40; i++) {
        hex[2 * i] = digits[m[i] >> 4];
        hex[2 * i + 1] = digits[m[i] & 15];
    }
    hex[0x80] = 0;
    if (bounds) {
        for (unsigned i = 0; i < 0x60; i++) {
            bh[2 * i] = digits[bounds[i] >> 4];
            bh[2 * i + 1] = digits[bounds[i] & 15];
        }
        bh[0xc0] = 0;
    } else {
        bh[0] = '-';
        bh[1] = 0;
    }
    status_row row = status_begin(out, capacity);
    status_word(&row, "[X4LAN]");
    status_word(&row, "NATIVE_GATE");
    status_word(&row, "SPLINE_XFORM");
    status_u64(&row, "tick", tick);
    status_uint(&row, "site", site);
    status_hex64(&row, "request", request);
    status_uint(&row, "index", index);
    status_hex64(&row, "key", key);
    status_hex64(&row, "space", space);
    status_text(&row, "m", hex);
    status_key(&row, "b");
    status_append_text(&row, bh);
    status_append_text(&row, "\r\n");
    return status_end(&row);
}
static void scw_xform_note(unsigned site, void *component, const void *out, void *space) {
    const uint64_t tick = stats.issued;
    if (!scw_to || tick < scw_from || tick > scw_to) {
        return;
    }
    uint64_t id = 0, sid = 0;
    unsigned char m[0x40];
    if (!component || !read_local((const unsigned char *)component + 8, &id, 8)) {
        id = 0;
    }
    if (!space || !read_local((const unsigned char *)space + 8, &sid, 8)) {
        sid = 0;
    }
    if (!out || !read_local(out, m, 0x40)) {
        memset(m, 0, 0x40);
    }
    unsigned char b[0x60];
    int hb = 0;
    void *vt = NULL;
    uintptr_t fn = 0;
    if (component && read_local(component, &vt, 8) && vt &&
        read_local((const unsigned char *)vt + 0x14b0, &fn, 8) && fn == (uintptr_t)(X4P(SCW_BOUNDS_GETTER)) &&
        read_local((const unsigned char *)component + 0xc90, b, 0x30) &&
        read_local((const unsigned char *)component + 0xd20, b + 0x30, 0x30)) {
        hb = 1;
    }
    char row[640];
    const int n = scw_xform_row(row, sizeof(row), tick, site, scw_cur_key, scw_cur_index,
                                id ? world_identity_portable(id) : 0, sid ? world_identity_portable(sid) : 0,
                                m, hb ? b : NULL);
    if (n) {
        scw_append(row, n);
        InterlockedIncrement64(&scw_xform_rows);
    } else {
        InterlockedIncrement64(&scw_dropped);
    }
}
#define SCW_XFORM_HOOK(i)                                                                                \
    static __attribute__((noinline)) uint64_t scw_xform_hook##i(void *c, void *out, void *space,         \
                                                                uint64_t a4, uint64_t a5, uint64_t a6) { \
        const uint64_t r = ((scw_xform_fn)(void *)(X4P(SCW_XFORM_FN)))(c, out, space, a4, a5, a6);       \
        scw_xform_note(i, c, out, space);                                                                \
        return r;                                                                                        \
    }
SCW_XFORM_HOOK(0)
SCW_XFORM_HOOK(1)
static const void *scw_xform_hook(unsigned i) {
    return i ? (const void *)scw_xform_hook1 : (const void *)scw_xform_hook0;
}

/* ---- Arming: the rows, the route queue watch, the test delay ---- */

/* gate.spline_calc_watch(from,to): the rows' window. The probe's setup runs again after the load (a reloaded
 * UI repeats the configuration), so the same window is accepted again. */
static int scw_arm(double from, double to) {
    if (!isfinite(from) || !isfinite(to) || floor(from) != from || floor(to) != to || from < 1 || to < from ||
        to > 1e9) {
        scw_stage = "window";
        return 0;
    }
    if (scw_to) {
        return (uint64_t)from == scw_from && (uint64_t)to == scw_to && scw_owned();
    }
    if (!scw_xform_pins()) {
        scw_stage = "xform_pins";
        return 0;
    }
    for (unsigned i = 0; i < SCW_XFORM_SITES; i++) {
        if (scw_xform_state(i) != 0) {
            scw_stage = "xform_site";
            return 0;
        }
    }
    if (!scw_install()) {
        return 0;
    }
    scw_xform_on = 1; /* before the switch: the view hides the sites from the first byte written */
    if (!scw_xform_switch(1)) {
        scw_xform_on = 0;
        scw_stage = "xform_busy";
        return 0;
    }
    scw_xform_rows = 0;
    scw_from = (uint64_t)from;
    scw_to = (uint64_t)to;
    return 1;
}
/* gate.route_queue_watch(from,to): ROUTE_QUEUE rows in [from,to]. With the phase, armed before it; the
 * setup's repeat is accepted with the same window. */
static int rqw_arm(double from, double to) {
    if (!isfinite(from) || !isfinite(to) || floor(from) != from || floor(to) != to || from < 1 || to < from ||
        to > 1e9) {
        scw_stage = "rqw_window";
        return 0;
    }
    if (rqw_to) {
        return (uint64_t)from == rqw_from && (uint64_t)to == rqw_to && scw_owned();
    }
    if (!scw_phase_on || !scw_installed) {
        scw_stage = "rqw_phase";
        return 0;
    }
    rqw_rows = 0;
    rqw_from = (uint64_t)from;
    rqw_to = (uint64_t)to;
    return 1;
}
/* gate.spline_calc_delay(ms): test only; 1..SCW_DELAY_MAX_MS, repeatable with the same value (the setup's
 * repeat). */
static int scw_delay_arm(double ms) {
    if (!isfinite(ms) || floor(ms) != ms || ms < 1 || ms > SCW_DELAY_MAX_MS) {
        scw_stage = "delay";
        return 0;
    }
    if (scw_delay_ms) {
        return (LONG)ms == scw_delay_ms && scw_owned();
    }
    if (!scw_install()) {
        return 0;
    }
    scw_delayed = 0;
    InterlockedExchange(&scw_delay_ms, (LONG)ms);
    return 1;
}
