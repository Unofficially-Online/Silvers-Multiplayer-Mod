/* Creation trace, part: the fixture, errors, snapshots, records, the selected construction and the lock. */

/* ---- The fixture, errors and records ---- */

/* The one construction this trace follows. */
#define CREATION_MANIFEST \
    "CREATION_TRACE_2;handle=0000000500000003;macro=ship_arg_xl_builder_01_a_macro;owner=player;tick=5"
enum creation_error {
    CREATION_E_TOKEN = 1,
    CREATION_E_THREAD = 2,
    CREATION_E_CALLER = 4,
    CREATION_E_SCOPE = 8,
    CREATION_E_READ = 16,
    CREATION_E_IDENTITY = 32,
    CREATION_E_OVERFLOW = 64,
    CREATION_E_OWNERSHIP = 128,
    CREATION_E_RETURN = 256,
    CREATION_E_BRANCH = 512,
    CREATION_E_UNWIND = 1024
};
typedef struct {
    uint64_t tls, time, rng, rng_pointer, object, runtime, controller, agent, timer;
    uint64_t controller_type, controller_owner, slots, controller_agent, agent_owner;
    uint64_t cache_time, cache_index, other_time;
    unsigned thread, ui, main, view, read, write, reads, direct_reads, stable;
    registry_origin_identity identity;
    unsigned char navigation[2][416], parameters[2][416];
} creation_snapshot;
typedef struct {
    uint64_t enter, leave, handle, phase_order, caller, args[10], result;
    uint64_t range_verified, range_pc, range_context_pc, range_entity, range_script_hash;
    unsigned kind, count, parent, depth, error, result_kind, complete, foreign, unwound;
    unsigned range_source, range_reads, range_depth;
    unsigned stage, subject, aux_reads;
    uint64_t proposed_type, published_before, published_after, rng_before, rng_after;
    char range_script[96];
    creation_snapshot before, after;
} creation_record;
typedef struct {
    uint64_t handle, phase_order, phase2_order, builder_order, builder_runtime;
    uint64_t reserved_tick, execution_tick;
    uint64_t object, runtime, controller, agent;
    uint64_t prior_static, callback_order, callback_tick, true_owner;
    unsigned a_error, b_error, a_closed, b_closed, static_count, excluded_count, unresolved_count,
            ancillary_rng, foreign_callbacks;
    unsigned state, thread, generate_count, initialize_count, pilot_count, navigation_count, agent_count,
            setter_count;
} creation_token;

/* ---- State (under creation_lock; the flags are also read with interlocked loads) ---- */

/* The records and the selected construction; creation_rng.h, creation_attach.h and registry_creation.h use
 * them under the same lock. */
static creation_record creation_records[CREATION_CAPACITY];
static creation_token creation_selected;
static SRWLOCK creation_lock = SRWLOCK_INIT;
static unsigned creation_count;
/* Started, enabled and closing: UI thread at configure and stop. The window: opened by the MD note, closed by
 * the bind, an abort or the stop. */
static volatile LONG creation_started, creation_enabled, creation_closing, creation_window;
static uint64_t creation_failures, creation_dropped, creation_open, creation_peak, creation_restore_open,
        creation_restore_failures;
static unsigned creation_first_error;
static _Thread_local unsigned creation_current; /* this thread's open record */
static unsigned creation_owned;
static uint64_t creation_original_words[CREATION_HOOK_COUNT][2],
        creation_patched_words[CREATION_HOOK_COUNT][2];
static int creation_hooks_owned(void);
/* The opt-in construction random-state intervention (determinism/random/creation_rng.h). */
static void creation_rng_begin(unsigned, unsigned, uintptr_t, const uint64_t *, unsigned *);
static void creation_rng_end(unsigned, int);
static void creation_rng_stop_locked(void);

/* Records an error; the caller holds creation_lock. */
static void creation_error_locked(unsigned error) {
    if (!error) {
        return;
    }
    if (!creation_first_error) {
        creation_first_error = error;
    }
    ++creation_failures;
    if (creation_selected.state < 4) {
        creation_selected.a_error |= error;
    } else {
        creation_selected.b_error |= error;
    }
}
