/* Registry origin scope: the record of one hooked AI, interrupt or radar call while it runs.
 * A creation seen inside such a call can then name its origin: caller, script, RNG word before and after.
 * Use it to read where a new ship's first update came from; the hooks open and close it around X4's call.
 * Turn on: scopes open with the AI, interrupt and radar hooks; notes need native_gate_registry_md_trace.
 * Limits: provenance only; a scope never changes X4 state or decides whether an object may be enrolled.
 * History: docs/native/history/registry_origin_scope.md */

/* Entry points: prototypes only. The bodies are in determinism/creation/registry_origin.h (enter, leave,
 * abort, capture, enable, close, tls, rng) and diagnostics/traces/creation_trace.h (creation_range_*).
 *   registry_origin_enter / _leave / _abort   the AI, interrupt and radar hooks, around X4's original call
 *   registry_origin_tls, registry_origin_rng   those hooks and the creation RNG, before enter */

/* ---- Sources and presence states ---- */

/* Which kind of hook opened the scope. */
enum registry_origin_source {
    REGISTRY_ORIGIN_UNKNOWN,
    REGISTRY_ORIGIN_AI,
    REGISTRY_ORIGIN_RANGE,
    REGISTRY_ORIGIN_EVENT,
    REGISTRY_ORIGIN_RADAR
};
/* A passive snapshot, never a lease or an enrollment verdict: PRESENT means the listed reads matched. */
enum registry_presence_state {
    PRESENCE_UNOBSERVED,
    PRESENCE_ABSENT,
    PRESENCE_UNREADABLE,
    PRESENCE_UNSUPPORTED,
    PRESENCE_PARTIAL,
    PRESENCE_PRESENT
};

/* ---- Records ---- */

/* The identity reads at one moment, copied for rows (raw values, never followed). */
typedef struct {
    uint64_t object, type, actual, owner_getter, owner, controller, controller_type, controller_owner, slots,
            agent, agent_owner;
    uint64_t raw_type, raw_owner_getter, raw_controller_type;
    unsigned reads, object_state, owner_state, controller_state, agent_state, reserved;
} registry_presence_sample;
/* Two samples of one object and whether they agreed. */
typedef struct {
    registry_presence_sample first, second;
    unsigned recorded, stable;
} registry_origin_identity;
/* One pending entry's origin, kept in registry_pending[] (determinism/creation/registry_native.h). */
typedef struct {
    uint64_t caller, verified_caller, context, exec, program, begin, end, pc, context_pc;
    uint64_t type, entity, rng_before, rng_after, time, script_hash, result;
    unsigned recorded, source, caller_source, reads, error, complete, mode, depth, ui, view;
    char script[96];
    registry_origin_identity identity;
} registry_pending_origin;
/* One hooked call in progress, on the hook's stack, linked to the thread's previous scope. */
typedef struct registry_origin_scope {
    struct registry_origin_scope *previous;
    registry_pending_origin *notes[16];
    void *context, *exec, *program, *tls;
    uint64_t *rng;
    uintptr_t caller;
    uint64_t begin, end;
    unsigned source, mode, count, admitted, creation_index, closed;
    /* Indices into separately resident diagnostic storage, not actor slots. */
    unsigned creation_notes[16], creation_note_count, creation_owner_thread;
} registry_origin_scope;

/* ---- Prototypes ---- */

static unsigned creation_range_enter(const registry_origin_scope *);
static void creation_range_leave(unsigned, uint64_t);
static void creation_range_abort(unsigned);
static void *registry_origin_tls(void);
static uint64_t *registry_origin_rng(void *);
static void registry_origin_enter(registry_origin_scope *, unsigned, uintptr_t, void *, void *, void *,
                                  uint64_t, uint64_t, unsigned, void *, uint64_t *);
static void registry_origin_leave(registry_origin_scope *, uint64_t);
static void registry_origin_abort(registry_origin_scope *);
static void registry_origin_capture(registry_pending_origin *, void *, uint64_t);
static int registry_origin_enable(void);
static void registry_origin_close(void);
