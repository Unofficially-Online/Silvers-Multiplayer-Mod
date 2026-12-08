/* Transition rows: one row per TransitionEvent that X4 delivers, the event that starts a highway entry.
 * Joined with the warp rows, they show where two clients' highway entries part: post time, delivery or warp.
 * Use it when a ship warps into a highway at different ticks on two clients.
 * Turn on: native_gate_transition_rows = true (diagnostic, off by default); needs the world identities.
 * Limits: read only, the original always runs. A ring of 8192 rows: older rows are reported as evicted.
 * History: docs/native/history/transition_rows.md */

/* How it works.
 * TransitionEvent's dispatch entry in its vtable points at trr_dispatch, which writes one row per delivery
 * and then runs X4's Dispatch. A row holds the tick, the ordinal in the tick, the gate's key and class, the
 * ship's key, the flag, the event's time, the delivery time and whether it ran on the UI thread. Not part of
 * the get-up fixture. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/transitions/lua/transition_rows_lua.h.
 *   trr_arm()                       gate.transition_rows(): the probe, before the first admitted frame
 *   trr_dispatch(e, l, arg, time)   called by X4: TransitionEvent's dispatch slot points here
 *   trr_check()                     every gate tick: entry and pin unchanged, else stop
 *   trr_restore()                   at the stop: the slot back
 *   trr_owned()                     the gate's ownership check of all sites
 *   trr_row(i, out, size)           gate.transition_row(i): the probe's drain (TRANSITION_ROW)
 *   trr_status(out, size)           gate.transition_rows_status(): at the stop (TRANSITION_ROWS_STOP) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_transition_rows    diagnostic, off
 *   native_gate_world_identities   needed (on by default): rows name objects by their portable keys
 *   Stop reason: TRR_STOP_REASON, when the entry or the pinned Dispatch changed.
 *   Status: trr_status, one row; trr_row, one row per delivery. Tools parse their keys. */

/* ---- The entry, the pin and the state ---- */

#define TRR_ENTRY 0x2ba9fa0u    /* U::TransitionEvent vtable 0x2ba9f90 slot 2 */
#define TRR_DISPATCH 0x9abe30u  /* U::TransitionEvent::Dispatch */
#define TRR_DISPATCH_SIZE 0xa7u
#define TRR_DISPATCH_SHA "9de5c8c6b5a65123dd159dc08921e2b9ffa6bc6324b86921d67a4164a06906d3"
#define TRR_RING 8192u /* rows kept */
/* registered in docs/LOCKSTEP-REGISTRY.txt */
#define TRR_STOP_REASON 145u
typedef void (*trr_fn)(void *, void *, void *, double);
/* One delivery. */
typedef struct {
    uint64_t tick, gate, object, time, now;
    uint32_t ordinal, gate_class;
    uint8_t gate_klass, object_klass, flag, ui;
} trr_row_t;
/* installed, restored and stage: the UI thread at arming, the main thread at the stop. The counters are
 * interlocked; a delivering thread writes the ring at the index it reserved. */
static int trr_installed, trr_restored;
static volatile LONG trr_active;
static volatile LONG64 trr_calls, trr_rows, trr_failures;
static uint64_t trr_tick = UINT64_MAX;
static volatile LONG trr_ordinal;
static trr_row_t trr_ring[TRR_RING];
static trr_fn trr_original_override; /* tests only; NULL runs TransitionEvent::Dispatch */
static const char *trr_stage = "idle";

/* ---- Pin and ownership ---- */

static int trr_pins(void) {
    return hash_ok(X4P(TRR_DISPATCH), TRR_DISPATCH_SIZE, TRR_DISPATCH_SHA);
}
static void trr_dispatch(void *event, void *listener, void *arg, double time);
static int trr_owned(void) {
    return !trr_installed || *(void *volatile *)(X4P(TRR_ENTRY)) == (void *)trr_dispatch;
}

/* ---- The wrapper ---- */

/* One delivery's row, then X4's Dispatch. tls: the calling thread's TLS block (slot 0), NULL when unset. */
static void trr_run(trr_fn original, const unsigned char *tls, void *event, void *listener, void *arg,
                    double time) {
    InterlockedIncrement64(&trr_calls);
    if (InterlockedCompareExchange(&trr_active, 0, 0) && stats.active && boot_phase == 3 && stats.issued) {
        trr_row_t r;
        memset(&r, 0, sizeof(r));
        r.tick = stats.issued;
        r.ui = GetCurrentThreadId() == ui_thread;
        if (r.ui && trr_tick != stats.issued) {
            trr_tick = stats.issued;
            InterlockedExchange(&trr_ordinal, 0);
        }
        r.ordinal = (uint32_t)InterlockedIncrement(&trr_ordinal);
        uint64_t runtime = 0;
        unsigned klass = WORLD_KEY_NONE;
        void *vtable = NULL;
        if (listener && read_local((unsigned char *)listener + 8, &runtime, 8) && runtime) {
            r.gate = world_identity_key(runtime, &klass);
        }
        r.gate_klass = (uint8_t)klass;
        if (listener && read_local(listener, &vtable, 8)) {
            r.gate_class = (unsigned char *)vtable >= image && (unsigned char *)vtable < X4P(0x6fa9000)
                                   ? (uint32_t)(X4R((unsigned char *)vtable))
                                   : 0xffffffffu;
        }
        runtime = 0;
        klass = WORLD_KEY_NONE;
        if (event && read_local((unsigned char *)event + 0x18, &runtime, 8) && runtime) {
            r.object = world_identity_key(runtime, &klass);
        }
        r.object_klass = (uint8_t)klass;
        if (event) {
            read_local((unsigned char *)event + 0x20, &r.flag, 1);
        }
        memcpy(&r.time, &time, 8);
        if (tls) {
            read_local(tls + 0x300, &r.now, 8);
        }
        LONG64 index = InterlockedIncrement64(&trr_rows) - 1;
        trr_ring[(uint64_t)index % TRR_RING] = r;
    }
    original(event, listener, arg, time);
}
/* noinline keeps the TEB read out of the caller. */
static __attribute__((noinline)) void trr_dispatch(void *event, void *listener, void *arg, double time) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    trr_run(trr_original_override ? trr_original_override : (trr_fn)(X4P(TRR_DISPATCH)),
            tls ? (const unsigned char *)tls[0] : NULL, event, listener, arg, time);
}

/* ---- Arm, check, restore ---- */

/* Before the first admitted frame, UI thread; needs the world identities. */
static int trr_arm(void) {
    if (trr_installed) {
        return stats.active != 0; /* Identical rerun after a loading-UI reload. */
    }
    if (!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!world_identity_installed) {
        trr_stage = "needs";
        return 0;
    }
    if (!trr_pins()) {
        trr_stage = "pins";
        return 0;
    }
    trr_calls = trr_rows = trr_failures = 0;
    trr_tick = UINT64_MAX;
    trr_ordinal = 0;
    InterlockedExchange(&trr_active, 1);
    if (!script_rng_slot_swap(TRR_ENTRY, X4P(TRR_DISPATCH), (void *)trr_dispatch)) {
        InterlockedExchange(&trr_active, 0);
        trr_stage = "entry";
        return 0;
    }
    trr_installed = 1;
    trr_restored = 0;
    trr_stage = "armed";
    return 1;
}
/* Main-thread tick check; any failure stops the gate with TRR_STOP_REASON. */
static int trr_check(void) {
    if (InterlockedCompareExchange64(&trr_failures, 0, 0)) {
        return 0;
    }
    const char *why = !trr_owned() ? "entry_changed" : !trr_pins() ? "block_changed" : NULL;
    if (why) {
        trr_stage = why;
        InterlockedIncrement64(&trr_failures);
        return 0;
    }
    return 1;
}
static void trr_restore(void) {
    InterlockedExchange(&trr_active, 0);
    if (!trr_installed) {
        return;
    }
    if (!script_rng_slot_swap(TRR_ENTRY, (void *)trr_dispatch, X4P(TRR_DISPATCH))) {
        return; /* a foreign value stays */
    }
    trr_installed = 0;
    trr_restored = 1;
}

/* ---- Rows and status ---- */

static char trr_klass_char(uint8_t klass) {
    return klass == WORLD_KEY_CREATED ? 'c' : klass == WORLD_KEY_SAVED ? 's' : '-';
}
/* Row index of the ring; "evicted=1" when the ring has passed it. */
static int trr_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&trr_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)TRR_RING && index < (uint64_t)(count - (LONG64)TRR_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const trr_row_t *r = &trr_ring[index % TRR_RING];
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_uint(&row, "ordinal", r->ordinal);
    status_key(&row, "gate");
    status_append_char(&row, trr_klass_char(r->gate_klass));
    status_append_text(&row, ":");
    status_append_hex64(&row, r->gate);
    status_hex_digits(&row, "class", r->gate_class, 8);
    status_key(&row, "object");
    status_append_char(&row, trr_klass_char(r->object_klass));
    status_append_text(&row, ":");
    status_append_hex64(&row, r->object);
    status_uint(&row, "flag", r->flag);
    status_hex64(&row, "time", r->time);
    status_hex64(&row, "now", r->now);
    status_uint(&row, "ui", r->ui);
    return status_end(&row);
}
static int trr_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", trr_installed);
    status_i64(&row, "calls", trr_calls);
    status_i64(&row, "rows", trr_rows);
    status_int(&row, "restored", trr_restored);
    status_text(&row, "stage", trr_stage);
    status_i64(&row, "failures", trr_failures);
    return status_end(&row);
}
