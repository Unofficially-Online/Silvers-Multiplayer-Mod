/* Worker layout: X4's pathing batches and Jolt's concurrency laid out as for W job threads on every PC.
 * X4 sizes both from the PC's own thread count, so PCs with other CPUs put the same ships into other batches
 * and part within ticks. Before the world's first pathing pass the batches are made anew for W.
 * Turn on: native_gate_worker_layout = W (4..32); on in every session with 30, after serial pathing.
 * Limits: every batch must still be empty at that pass, else stop 224; the job threads stay the PC's.
 * History: docs/native/history/worker_layout.md */

/* How it works.
 * X4's pathing manager deals every new agent round-robin into two vectors of batches, which its constructor
 * sizes from the job thread count. At the first pathing wake after the arm, while the pathing thread waits,
 * both vectors are resized with X4's own code to the split for W and both round-robin indices set to 0.
 * Agents the load queued are dealt at that pass, into the new layout. Jolt asks for its concurrency through
 * one vtable slot, which answers W while armed. The Linux twin is linux/gate_worker_layout.h. */

/* Entry points (callers in core/gate.c; the lua_* ones in lua/worker_layout_lua.h).
 *   wlay_arm(w, pc)              lua_worker_layout, from the probe before the load: pins, counts, Jolt slot
 *   wlay_apply(manager)          path_release, the first pathing wake after the arm: lay out the batches
 *   wlay_check()                 path_release, every admitted step: laid out and the slot ours, else stop 224
 *   wlay_restore()               finish, at the stop: Jolt's slot back
 *   wlay_jolt_concurrency(self)  called by Jolt through the vtable slot, on any thread
 *   wlay_status(out, size)       lua_worker_layout_status: the WORKER_LAYOUT status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_worker_layout       W, 4..32: 30 in every session (needs native_gate_serial_pathing)
 *   native_gate_worker_layout_test  test only: {slot, W'} gives one client another PC's layout;
 *                                   {slot, P, W'} lays it out as X4 does for P workers, then as for W'
 * Stop reason WLAY_STOP_REASON; the status row's stage says why. */

/* ---- X4's code and data (9.00 addresses; the build table maps later builds) ---- */

#define WLAY_JTM X4_RVA_JOB_THREAD_MANAGER_INSTANCE              /* JobThreadManager* */
#define WLAY_JTM_WORKERS 0x528u          /* its worker count (unsigned) */
/* the two batch vectors {begin, end, capacity}, kind 0 then kind 1 */
#define WLAY_VECTORS X4_OFF_PATHING_MANAGER_BATCHES
/* AssignAgentToBatch's round-robin index, one per vector */
#define WLAY_NEXT X4_OFF_PATHING_MANAGER_BATCH_NEXT
#define WLAY_PENDING X4_OFF_PATHING_MANAGER_NEW_AGENTS /* the new-agent list: count, then its sentinel */
#define WLAY_BATCH 0x20u /* a batch's size: +0 kind byte, +8 count, +0x10 sentinel, +0x18 cursor */
#define WLAY_RESERVE 0xf1fad0u /* std::vector<Batch>::_Reallocate_exactly(vector, n) */
#define WLAY_BATCH_CTOR 0xf16920u /* a batch's list at element+8 (count, sentinel, cursor at the sentinel) */
#define WLAY_DESTROY 0xf28870u /* _Destroy_range(first, last) of batches */
#define WLAY_CTOR_BLOCK 0xeabb9eu /* the constructor's layout from the worker count */
#define WLAY_JOLT_SLOT 0x2a2aba8u /* XPhys::XJobSystem vtable 0x2a2aba0, slot 1 */
#define WLAY_JOLT_FN 0xc5940u /* GetMaxConcurrency: min([JTM+0x528], INT_MAX) */
#define WLAY_STOP_REASON 224u
#define WLAY_MIN 4u
#define WLAY_MAX 32u

/* ---- State ---- */

/* X4's own functions for the batch vectors, set by the arm. */
typedef void (*wlay_reserve_fn)(void *vector, uint64_t n);
typedef void *(*wlay_ctor_fn)(void *list, void *element);
typedef void (*wlay_destroy_fn)(void *first, void *last);
static wlay_reserve_fn wlay_reserve;
static wlay_ctor_fn wlay_ctor;
static wlay_destroy_fn wlay_destroy;
/* Counts: the arm sets the wanted ones, the apply records what X4 had (native, next). */
static unsigned wlay_workers, wlay_native_workers, wlay_layout[2], wlay_native[2], wlay_next[2], wlay_pc,
        wlay_pc_layout[2];
/* 1 from the arm until the apply or the stop takes it. */
static volatile LONG wlay_pending;
static int wlay_armed, wlay_applied, wlay_jolt, wlay_restored;
static uint64_t wlay_pass_at, wlay_pending_agents;
/* What the Jolt slot answers; read by Jolt's threads. */
static volatile int wlay_jolt_value;
/* The last step of the arm or the apply, or why it failed. */
static const char *wlay_stage = "idle";

/* ---- X4's split ---- */

/* X4's constructor's split for w workers: out[0] kind 0 batches, out[1] kind 1. */
static void wlay_split(unsigned w, unsigned out[2]) {
    unsigned a = w - 1u, b = (2u * w) / 3u, k1 = a < b ? a : b;
    if (k1 < 1u) {
        k1 = 1u;
    }
    out[1] = k1;
    out[0] = w - k1;
}

/* ---- Pins and the Jolt slot ---- */

/* The Jolt slot's answer while armed. */
static int wlay_jolt_concurrency(const void *self) {
    (void)self;
    return wlay_jolt_value;
}
/* X4's pathing manager; NULL before the image is known. */
static unsigned char *wlay_manager(void) {
    unsigned char *m = NULL;
    return image && read_local(X4P(PATH_DET_MANAGER), &m, 8) ? m : NULL;
}
/* X4's code this module relies on is as pinned. */
static int wlay_pins(void) {
    return hash_ok(X4P(0xeaf2b0), 216,
                   "c44bc6f94a518ef5613a518587617c01250558926488dac7a80f14a970039e11") && /* AssignAgentToBatch */
           hash_ok(X4P(WLAY_CTOR_BLOCK), 215,
                   "1d2a5d094b5eea5ff4dceac3425a346095793b15099dbab5c6605e9eb441f253") &&
           hash_ok(X4P(WLAY_BATCH_CTOR), 94,
                   "dde98228fe9e00dd7cc6fb359eae2a42a1e0d0a550a9483ec29493021b524c30") &&
           hash_ok(X4P(WLAY_RESERVE), 202,
                   "3db8966ae437726388698f3f932bd78bb60eeba5256096fdaca57713ba0e6ea7") &&
           hash_ok(X4P(WLAY_DESTROY), 128,
                   "9a89da1efd2da25e4d7edd808c8b25893db847fa2125249607f4131bd91c22dc") &&
           hash_ok(X4P(WLAY_JOLT_FN), 24,
                   "ea41983c8853e368253719bebeee39612ea260cb5719e633669388722b04aaa6") &&
           hash_ok(X4P(0x14bd095), 75,
                   "1cdaade74bb0a78b3e6c4a556565cc531071d26ec2c627ad7c4fc24cf3286599"); /* the count's clamp */
}
/* The Jolt slot from expected to value by compare-and-swap; the vtable is read-only memory. */
static int wlay_slot_swap(void *expected, void *value) {
    unsigned char *p = X4P(WLAY_JOLT_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}

/* ---- Arm ---- */

/* Before the load: the pins, the counts, the Jolt slot; the batches wait for the first pathing wake.
 * pc (test only, 0 = none): first lay the batches out as X4 does on a PC with pc workers. */
static int wlay_arm(unsigned w, unsigned pc) {
    if (wlay_armed) {
        return wlay_workers == w && wlay_pc == pc;
    }
    if (w < WLAY_MIN || w > WLAY_MAX || (pc && (pc < WLAY_MIN || pc > WLAY_MAX)) || !image) {
        wlay_stage = "value";
        return 0;
    }
    if (!wlay_pins()) {
        wlay_stage = "pins";
        return 0;
    }
    unsigned char *jtm = NULL;
    if (!read_local(X4P(WLAY_JTM), &jtm, 8) || !jtm ||
        !read_local(jtm + WLAY_JTM_WORKERS, &wlay_native_workers, 4)) {
        wlay_stage = "jtm";
        return 0;
    }
    if (!wlay_manager()) {
        wlay_stage = "manager";
        return 0;
    }
    if (*(void **)(X4P(WLAY_JOLT_SLOT)) != (void *)(X4P(WLAY_JOLT_FN))) {
        wlay_stage = "slot";
        return 0;
    }
    if (!wlay_reserve) {
        wlay_reserve = (wlay_reserve_fn)(void *)(X4P(WLAY_RESERVE));
    }
    if (!wlay_ctor) {
        wlay_ctor = (wlay_ctor_fn)(void *)(X4P(WLAY_BATCH_CTOR));
    }
    if (!wlay_destroy) {
        wlay_destroy = (wlay_destroy_fn)(void *)(X4P(WLAY_DESTROY));
    }
    wlay_workers = w;
    wlay_split(w, wlay_layout);
    wlay_jolt_value = (int)w;
    wlay_pc = pc;
    if (pc) {
        wlay_split(pc, wlay_pc_layout);
    } else {
        memset(wlay_pc_layout, 0, sizeof(wlay_pc_layout));
    }
    if (!wlay_slot_swap(X4P(WLAY_JOLT_FN), (void *)wlay_jolt_concurrency)) {
        wlay_stage = "slot_swap";
        return 0;
    }
    wlay_jolt = 1;
    wlay_armed = 1;
    wlay_restored = 0;
    wlay_applied = 0;
    wlay_stage = "armed";
    InterlockedExchange(&wlay_pending, 1);
    return 1;
}

/* ---- Laying out the batches ---- */

/* An empty batch: no member, its cursor at its sentinel, the sentinel linked to itself. */
static int wlay_batch_empty(unsigned char *batch) {
    uint64_t count = 1;
    uintptr_t sentinel = 0, cursor = 0, links[2] = {0, 0};
    return read_local(batch + 8, &count, 8) && read_local(batch + 0x10, &sentinel, 8) &&
           read_local(batch + 0x18, &cursor, 8) && !count && sentinel && cursor == sentinel &&
           read_local((void *)sentinel, links, 16) && links[0] == sentinel && links[1] == sentinel;
}
/* The two vectors resized to want[] batches with X4's own code: surplus batches destroyed, missing ones made
 * as the constructor makes them (kind byte, empty list). Every batch is empty (wlay_apply checked). */
static void wlay_resize(unsigned char *manager, const unsigned want_layout[2]) {
    for (unsigned v = 0; v < 2; v++) {
        unsigned char *vector = manager + WLAY_VECTORS + 0x18u * v;
        unsigned want = want_layout[v],
                 have = (unsigned)((uintptr_t)(*(unsigned char **)(vector + 8) - *(unsigned char **)vector) /
                                   WLAY_BATCH);
        if (have > want) {
            unsigned char *begin = *(unsigned char **)vector, *end = *(unsigned char **)(vector + 8),
                          *keep = begin + (uintptr_t)want * WLAY_BATCH;
            wlay_destroy(keep, end);
            *(unsigned char **)(vector + 8) = keep;
        } else if (have < want) {
            uint64_t capacity =
                    (uint64_t)((uintptr_t)(*(unsigned char **)(vector + 0x10) - *(unsigned char **)vector) /
                               WLAY_BATCH);
            if (capacity < want) {
                /* X4's reserve would copy each cursor, which then names a freed sentinel: grow from empty. */
                unsigned char *begin = *(unsigned char **)vector, *end = *(unsigned char **)(vector + 8);
                wlay_destroy(begin, end);
                *(unsigned char **)(vector + 8) = begin;
                have = 0;
                wlay_reserve(vector, want);
            }
            for (unsigned b = have; b < want; b++) {
                unsigned char *element = *(unsigned char **)(vector + 8);
                element[0] = (unsigned char)v;
                wlay_ctor(element + 8, element);
                *(unsigned char **)(vector + 8) = element + WLAY_BATCH;
            }
        }
    }
}
/* path_release, before the wake: no pass runs. 1 = laid out or nothing to do, 0 = refused. */
static int wlay_apply(unsigned char *manager) {
    if (!InterlockedCompareExchange(&wlay_pending, 0, 0)) {
        return 1;
    }
    InterlockedExchange(&wlay_pending, 0);
    if (!manager) {
        wlay_stage = "manager";
        return 0;
    }
    uint64_t pending = 1;
    if (!read_local(manager + WLAY_PENDING, &pending, 8)) {
        wlay_stage = "unreadable";
        return 0;
    }
    unsigned char *bounds[2][3];
    for (unsigned v = 0; v < 2; v++) {
        if (!read_local(manager + WLAY_VECTORS + 0x18u * v, bounds[v], 24) || !bounds[v][0] ||
            bounds[v][1] < bounds[v][0] || bounds[v][2] < bounds[v][1] ||
            (uintptr_t)(bounds[v][1] - bounds[v][0]) % WLAY_BATCH) {
            wlay_stage = "unreadable";
            return 0;
        }
        wlay_native[v] = (unsigned)((uintptr_t)(bounds[v][1] - bounds[v][0]) / WLAY_BATCH);
        for (unsigned b = 0; b < wlay_native[v]; b++) {
            unsigned char *batch = bounds[v][0] + (uintptr_t)b * WLAY_BATCH;
            if (!wlay_batch_empty(batch) || batch[0] != (unsigned char)v) {
                wlay_stage = "occupied";
                return 0;
            }
        }
    }
    /* Agents waiting on the new-agent list are dealt at the pass: after the layout, from index 0. */
    wlay_pending_agents = pending;
    if (wlay_pc) {
        wlay_resize(manager, wlay_pc_layout); /* test: this client's PC as X4 would lay it out */
    }
    wlay_resize(manager, wlay_layout);
    for (unsigned v = 0; v < 2; v++) {
        uint64_t zero = 0;
        if (!read_local(manager + WLAY_NEXT + 8u * v, &wlay_next[v], 4)) {
            wlay_next[v] = UINT32_MAX;
        }
        memcpy(manager + WLAY_NEXT + 8u * v, &zero, 8);
    }
    /* Check the result: the counts, kinds and empty lists. */
    for (unsigned v = 0; v < 2; v++) {
        unsigned char *begin = *(unsigned char **)(manager + WLAY_VECTORS + 0x18u * v),
                      *end = *(unsigned char **)(manager + WLAY_VECTORS + 0x18u * v + 8);
        if ((uintptr_t)(end - begin) != (uintptr_t)wlay_layout[v] * WLAY_BATCH) {
            wlay_stage = "layout";
            return 0;
        }
        for (unsigned b = 0; b < wlay_layout[v]; b++) {
            if (!wlay_batch_empty(begin + (uintptr_t)b * WLAY_BATCH) ||
                begin[(uintptr_t)b * WLAY_BATCH] != (unsigned char)v) {
                wlay_stage = "layout";
                return 0;
            }
        }
    }
    wlay_applied = 1;
    wlay_pass_at = stats.issued;
    wlay_stage = "laid_out";
    return 1;
}

/* ---- Step check and restore ---- */

/* path_release of every admitted step, after wlay_apply: laid out, and the Jolt slot still ours. */
static int wlay_check(void) {
    if (!wlay_armed) {
        return 1;
    }
    if (!wlay_applied) {
        if (!strcmp(wlay_stage, "armed")) {
            wlay_stage = "not_laid_out";
        }
        return 0;
    }
    if (wlay_jolt && *(void **)(X4P(WLAY_JOLT_SLOT)) != (void *)wlay_jolt_concurrency) {
        wlay_stage = "slot_changed";
        return 0;
    }
    return 1;
}
/* Stop: Jolt's slot back. The batches keep the layout (empty or not, X4 deals into whatever there is). */
static void wlay_restore(void) {
    InterlockedExchange(&wlay_pending, 0);
    if (wlay_jolt) {
        if (wlay_slot_swap((void *)wlay_jolt_concurrency, X4P(WLAY_JOLT_FN))) {
            wlay_jolt = 0;
        } else {
            wlay_stage = "restore_foreign";
        }
    }
    if (wlay_armed && !wlay_jolt) {
        wlay_armed = 0;
        wlay_restored = 1;
    }
}

/* ---- Status row ---- */

static int wlay_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", wlay_armed);
    status_int(&row, "applied", wlay_applied);
    status_uint(&row, "workers", wlay_workers);
    status_uint(&row, "native_workers", wlay_native_workers);
    status_key(&row, "layout");
    status_append_uint(&row, wlay_layout[0]);
    status_append_text(&row, "+");
    status_append_uint(&row, wlay_layout[1]);
    status_key(&row, "native");
    status_append_uint(&row, wlay_native[0]);
    status_append_text(&row, "+");
    status_append_uint(&row, wlay_native[1]);
    status_uint(&row, "pc", wlay_pc);
    status_key(&row, "next");
    status_append_uint(&row, wlay_next[0]);
    status_append_text(&row, "/");
    status_append_uint(&row, wlay_next[1]);
    status_u64(&row, "pending", wlay_pending_agents);
    status_key(&row, "jolt");
    status_append_int(&row, wlay_jolt);
    status_append_text(&row, ":");
    status_append_int(&row, wlay_jolt_value);
    status_int(&row, "restored", wlay_restored);
    status_u64(&row, "at", wlay_pass_at);
    status_text(&row, "stage", wlay_stage);
    return status_length(&row);
}
