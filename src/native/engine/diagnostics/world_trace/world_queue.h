/* World queue: a trace of the path orders X4 queues for watched objects during the snapshot load.
 * It shows who hands an order to the pathing manager, when the manager passes it to the ship's agent, and
 * whether it arrived unchanged, so load-time order differences between PCs can be traced to their source.
 * Use it with the world trace and the player transition and get-up diagnostics, which read its receipts.
 * Turn on: native_gate_world_queue_trace = true, with native_gate_world_trace_early; off by default.
 * Limits: watched objects only; at most 512 events; it never reads an order after X4 owns it.
 * History: docs/native/history/world_queue.md */

/* How it works.
 * Three X4 sites are hooked: the manager's AddOrder (enqueue), the dispatch call in ApplyQueuedOrders, and
 * the agent's append that the dispatch makes. Each hooked call of a watched object becomes an event. A ledger
 * of order lifetimes ties a dispatch to its enqueue (transferred, claimed, retired), and a per-thread scope
 * ties an append to its dispatch. Observers (transition_hooks.h) get copies, never the ledger. */

/* Entry points (callers named).
 *   world_queue_configure()               diagnostics/world_trace/world_queue/world_queue_lua.h (gate.world_queue_trace_config), before the load
 *   world_queue_enqueue(manager, id, o)   called by X4: AddOrder's entry jump (thunk 2560)
 *   world_queue_append(agent, record)     called by X4: the append's entry jump (thunk 2624)
 *   world_queue_dispatch(command, agent)  called by X4: ApplyQueuedOrders' call site (forwarder, thunk 2688)
 *   world_queue_restore()                 core/gate.c at the stop
 *   world_queue_ready(), _events          diagnostics/world_trace/world_queue/world_queue_lua.h: the rows, UI thread
 *   world_queue_early_eligible()          NPC provenance, through the pointer diagnostics/world_trace/world_queue/world_queue_lua.h sets
 *   world_queue_tls()                     X4's block of this thread: here, world_action.h, world_values.h,
 *                                         world_position/
 *   world_queue_model_pins(), the observer pointers
 *                                         nobody since the 8 Dec cut (the transition observer's) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_world_queue_trace   diagnostic, off; needs native_gate_world_trace_early
 *   Status: WORLD_QUEUE_STOP and the WORLD_QUEUE_EVENT rows, in diagnostics/world_trace/world_queue/world_queue_lua.h. */

/* Parts, in include order (each needs only the ones above it):
 *   world_queue/source.h         who queued an order, and which watch it is for
 *   world_queue/record.h         an event's begin and end, reading an order, the lifetime ledger
 *   world_queue/hooks.h          the three observers and the entries X4 calls
 *   world_queue/install.h        pins, patching, the forwarder's unwind data, configure, ready
 * The load-state sample is its own module, world_queue_phase.h; the rows are diagnostics/world_trace/world_queue/world_queue_lua.h. */

/* ---- Limits, X4 sites and order types ---- */

#define WORLD_QUEUE_MAX 512u
#define WORLD_QUEUE_ENQUEUE 0xeacd40u
#define WORLD_QUEUE_APPEND 0xe89e40u
#define WORLD_QUEUE_DISPATCH 0xeacf60u
#define WORLD_QUEUE_ORDER_VTABLE 0x2c513d8u
#define WORLD_QUEUE_ABORT_VTABLE 0x2c513b8u
#define WORLD_QUEUE_ROLL_VTABLE 0x2c51538u
#define WORLD_QUEUE_ROTATION_VTABLE 0x2c51518u
#define WORLD_QUEUE_POSITION_VTABLE 0x2c514f8u
#define WORLD_QUEUE_MODEL_VTABLE 0x2c51c38u
typedef void (*world_queue_enqueue_fn)(void *, uint64_t, void *);
typedef void (*world_queue_append_fn)(void *, void *);
typedef void (*world_queue_dispatch_fn)(void *, void *);
#include "diagnostics/world_trace/world_queue_phase.h"

/* ---- Records ---- */

/* The current script ExecState's owner: its tag, Value, context and the context's lifetime. */
typedef struct {
    uintptr_t exec, value, context;
    uint64_t lifetime;
    unsigned tag;
} world_queue_guard;
/* One hooked call (kind 0 enqueue, 1 append, 2 dispatch): filled by its thread, published by complete. */
typedef struct {
    volatile LONG complete;
    unsigned kind, errors, thread, ui, boot, view, caller, order_type, payload_type, source_status,
            source_tag, name_status;
    uint64_t tick, saved, related, reference, enter, leave, enqueue, trace_event, rng, time, source_saved,
            source_pc;
    uintptr_t command, record, raw_caller;
    uint64_t dispatch_parent, order_value;
    unsigned order_size, caller_source, receipt_index, receipt_valid;
    unsigned char command_header[16], flags_before[13], flags_after[13];
    world_queue_guard source;
    world_queue_phase_sample phase;
    char name[96];
    unsigned char payload[WORLD_TRACE_COMMAND_BYTES];
} world_queue_event;

/* ---- Observers (set by the transition observer, removed in the 8 Dec cut: now always NULL) ---- */

/* Get a copy of an event on the stack, never a ledger entry or an order to keep. */
static void *(*world_queue_model_begin)(const world_queue_event *, void *);
static void (*world_queue_model_end)(void *, const world_queue_event *, void *);
/* The transition observers: independent of the ledger, they never call the original. */
static void *(*world_queue_transition_enqueue_begin)(void *, uint64_t, void *, uintptr_t, void *);
static void (*world_queue_transition_enqueue_end)(void *);
static void *(*world_queue_transition_dispatch_begin)(void *, void *, uintptr_t, void *);
static void (*world_queue_transition_dispatch_end)(void *, void *, void *);

/* ---- State ---- */

/* An order's lifetime in the ledger: state 1 transferred, 2 claimed, 3 retired. */
typedef struct {
    uintptr_t command, record;
    uint64_t runtime;
    unsigned event, state;
} world_queue_lifetime;
/* Events: a slot is claimed by the count, filled by the hooked thread. */
static world_queue_event world_queue_events[WORLD_QUEUE_MAX];
/* Lifetimes, under world_queue_lock. */
static world_queue_lifetime world_queue_lifetimes[WORLD_QUEUE_MAX];
/* Counters of any hooked thread (interlocked); open calls and their peaks under the lock. */
static volatile LONG64 world_queue_count, world_queue_order, world_queue_failures, world_queue_dropped,
        world_queue_preimport_calls;
static LONG64 world_queue_open, world_queue_peak, world_queue_restore_open;
static int world_queue_restoring;
static SRWLOCK world_queue_lock = SRWLOCK_INIT;
/* Rows handed out; the bit mask of patched sites; started (all UI thread). */
static unsigned world_queue_exported, world_queue_sites, world_queue_started;
static volatile LONG world_queue_enabled;
/* The three entry words, X4's and ours. */
static uint64_t world_queue_original[3], world_queue_patched[3];
/* Per thread: the open dispatch, so an append inside it can prove where it came from. */
typedef struct world_queue_dispatch_scope {
    struct world_queue_dispatch_scope *previous;
    world_queue_event *event;
    void *agent, *command;
    uint64_t runtime;
    unsigned token, thread, active, append_count;
} world_queue_dispatch_scope;
static DWORD world_queue_dispatch_tls = TLS_OUT_OF_INDEXES;
/* The forwarder's registered unwind data and the page it was registered for. */
static RUNTIME_FUNCTION world_queue_forward_unwind;
static DWORD64 world_queue_forward_base;
/* The NPC provenance guard: true only for its current live ExecState (tests replace it). */
static int (*world_queue_owner_matches)(uintptr_t native_current) = npc_provenance_current_matches;
static const unsigned world_queue_entries[3] = {WORLD_QUEUE_ENQUEUE, WORLD_QUEUE_APPEND,
                                                WORLD_QUEUE_DISPATCH};
static void *world_queue_tls(void);

/* ---- Admission ---- */

/* An early call: in the load, on the UI thread, within the boot's time limit, with a clean phase sample. */
static int world_queue_early_context(const world_queue_phase_sample *s, ULONGLONG now) {
    AcquireSRWLockShared(&world_queue_lock);
    int ok = world_queue_phase_verified && world_queue_enabled && !world_queue_restoring && stats.active &&
             world_trace_early && boot_mode && boot_phase == 2 && !stats.issued &&
             GetCurrentThreadId() == ui_thread && now >= boot_started &&
             now - boot_started <= boot_limit_ms() && s->status == 1 && s->view == 1;
    ReleaseSRWLockShared(&world_queue_lock);
    return ok;
}
/* For NPC provenance: true means an early call within the bounds, never "inside Load". */
static int __attribute__((unused)) world_queue_early_eligible(void) {
    world_queue_phase_sample phase;
    if (!world_queue_phase_verified || !world_queue_enabled || !stats.active || boot_phase != 2 ||
        stats.issued || GetCurrentThreadId() != ui_thread ||
        !world_queue_phase_read(read_local, world_queue_tls(), &phase)) {
        return 0;
    }
    return world_queue_early_context(&phase, GetTickCount64());
}
/* A hooked call is traced only while enabled, not restoring, inside the trace window; it counts as open. */
static int world_queue_admit(void) {
    AcquireSRWLockExclusive(&world_queue_lock);
    int admitted = world_queue_enabled && !world_queue_restoring && stats.active &&
                   stats.issued <= world_trace_last_tick;
    if (admitted && ++world_queue_open > world_queue_peak) {
        world_queue_peak = world_queue_open;
    }
    ReleaseSRWLockExclusive(&world_queue_lock);
    return admitted;
}
static void world_queue_leave(void) {
    AcquireSRWLockExclusive(&world_queue_lock);
    if (world_queue_open <= 0) {
        InterlockedIncrement64(&world_queue_failures);
    } else {
        --world_queue_open;
    }
    ReleaseSRWLockExclusive(&world_queue_lock);
}

/* ---- Parts ---- */

#include "diagnostics/world_trace/world_queue/source.h"
#include "diagnostics/world_trace/world_queue/record.h"
#include "diagnostics/world_trace/world_queue/hooks.h"
#include "diagnostics/world_trace/world_queue/install.h"
