/* World created: portable IDs for components X4 makes after the snapshot import, the same on every client.
 * Saved IDs cover only imported objects; new ships, pilots and modules need keys every client agrees on.
 * Each boundary names the last frame's new objects by parent, class, macro and rank; the seal, the load's.
 * Turn on: native_gate_created_identities, _portable_created and _created_load = true, on in every session.
 * Limits: only MoveWorker creations get IDs; a full table, overflow or salt exhaustion stops the gate (96).
 * History: docs/native/history/world_created.md */

/* How it works.
 * A jump at AutoIDMap::AssignNewID leads to created_assign, which runs X4's original once and notes the new
 * runtime ID and the thread's class. At the next gate boundary each still-present Component made on the
 * MoveWorker gets key = (parent's portable ID, class, macro hash) and ordinal = its rank among the frame's
 * creations of that key, parents first. ID = bit 63 | tick << 40 | a 40-bit hash of tick, key, ordinal and a
 * salt. No runtime ID, pointer, thread ID or wall time enters an ID. At the seal the load's own creations
 * get IDs the same way, with tick 0. */

/* Entry points (callers in core/gate.c; the lua_* ones in world_created/world_created_lua.h).
 *   created_arm(rows)              lua_created_identities, before the load
 *   portable_created_arm()         lua_portable_created: world_identity_key answers created IDs
 *   created_load_arm()             lua_created_load, after created_arm
 *   created_load_stacks_arm(min)   lua_created_load with a runtime ID: the load stacks diagnostic
 *   created_assign(object)         called by X4 through the thunk, on any thread
 *   created_begin()                the seal (first live frame): the load's objects first; 0 stops (96)
 *   created_frame(tick)            every gate boundary, main thread, MoveWorker joined; 0 stops (96)
 *   created_lookup, created_runtime_of, world_identity_portable   lookups for captures, keys and Lua
 *   created_capture_rows, created_take_rows   session/world_hash.h: world capture rows
 *   created_stop(), created_restore()   the stop
 *   created_status, created_row_text    lua_created_identities_status and lua_created_row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_created_identities   true (default; needs native_gate_world_identities)
 *   native_gate_portable_created     true (default): the ordering and keying modules use created IDs
 *   native_gate_created_load         true (default): the load's creations get IDs at the seal
 *   native_gate_created_rows         diagnostic: one row per assignment
 *   native_gate_created_load_stacks  diagnostic: = runtime ID; call stacks of the load's notes from it on
 * Stop reason CREATED_STOP_REASON. The Linux gate includes this file with CREATED_OWN_PLATFORM. */

/* Parts, in determinism/creation/world_created/, in include order (each needs only the ones above it):
 *   ids.h          guarded reads, the identity scheme and the live table
 *   hook.h         the hook's thread class and its notes of a creation
 *   load_stacks.h  the load stacks diagnostic
 *   notes.h        the load's notes and the hook itself
 *   resolve.h      the gate boundary: classify, retire, resolve, assign
 *   load.h         the load's creations, at the seal
 *   capture.h      world capture rows
 *   install.h      install, arm, stop
 *   rows.h         the CREATED status row and rows */

/* ---- X4's code (9.00 addresses; the build table maps later builds), the ID's layout, limits ---- */

/* The Linux gate (linux/gate_world_created.h) has its own hook, reads, macro and class lookups. */
#ifndef CREATED_OWN_PLATFORM
#define CREATED_ENTRY 0xcc220u
#define CREATED_THUNK 448u
#define CREATED_TYPE_OF(vtable) \
    vtable >= (uintptr_t)image &&X4R(vtable) < 0x6fa9000u ? (uint32_t)(X4R(vtable)) : 0xffffffffu
#endif
#define CREATED_BIT 0x8000000000000000ULL
#define CREATED_ORPHAN 1ULL
#define CREATED_TICK_SHIFT 40u
#define CREATED_TICK_LIMIT 0x7fffffULL
#define CREATED_HASH_MASK 0xffffffffffULL
#define CREATED_PENDING 131072u
/* live identities: a long session grows about 0.34 a tick */
#define CREATED_LIVE 524288u
#define CREATED_INDEX (CREATED_LIVE * 2u)
#define CREATED_BATCH_MAP (CREATED_PENDING * 2u)
#define CREATED_LOG 65536u
#define CREATED_SALTS 16u
#define CREATED_DOMAIN 0x58344c4352454154ULL /* "X4LCREAT" */
#define CREATED_CLASS_CACHE 1024u
#define CREATED_STOP_REASON 96u
#define CREATED_LOAD_NOTES (1u << 23)
#define CREATED_LOAD_MAX CREATED_PENDING /* created_resolve's batch arrays hold this many */
#define CREATED_LOAD_THREADS 16u

/* ---- Records and state ---- */

enum {
    CREATED_MOVEWORKER,
    CREATED_MAIN,
    CREATED_OTHER
};
/* native_gate_runtime_ids (determinism/creation/runtime_ids.h): who allocates, and from which list. */
#ifndef CREATED_OWN_PLATFORM
#ifndef X4MP_RUST_RUNTIME_IDS
static int rid_mode;
#else /* the Rust state as determinism/creation/runtime_ids/rust.h declares it, needed before it */
int *x4rid_state_rid_mode(void);
#define rid_mode (*x4rid_state_rid_mode())
#endif
static uint64_t rid_assign(void *object, void *caller);
#endif
enum {
    CREATED_KIND_COMPONENT = 1,
    CREATED_KIND_EXCLUDED,
    CREATED_KIND_OTHER
};
enum {
    CREATED_ROW_ASSIGN = 1,
    CREATED_ROW_RETIRE,
    CREATED_ROW_FOREIGN
};
#ifndef CREATED_OWN_PLATFORM
typedef uint64_t (*created_assign_fn)(void *);
#endif
typedef struct {
    uint64_t runtime;
    uint32_t thread, reserved;
} created_note_t;
typedef struct {
    uint64_t runtime, created;
    uint32_t tick, captured;
} created_live_t;
typedef struct {
    uint64_t runtime, parent_runtime, created, macro;
    uintptr_t object;
    uint32_t type, assigned;
} created_candidate_t;
typedef struct {
    uint64_t key;
    uint32_t value, stamp;
} created_slot_t;
typedef struct {
    uint64_t id, parent;
    uint32_t kind, tick, type, ordinal, thread;
    char macro[96];
} created_row_t;
typedef struct {
    uintptr_t vtable;
    unsigned kind;
} created_class_t;
static const unsigned created_excluded_classes[] = {11, 32, 42, 46, 58, 61, 97, 105};

static created_note_t *created_pending, *created_batch;
static unsigned created_pending_count;
static SRWLOCK created_pending_lock = SRWLOCK_INIT;
static created_live_t *created_live;
static unsigned created_live_count;
static uint32_t *created_by_runtime, *created_by_id; /* live position + 1; 0 empty */
static SRWLOCK created_lock = SRWLOCK_INIT;
static created_candidate_t *created_candidates;
static created_slot_t *created_parents, *created_ordinals;
static uint32_t created_stamp;
static created_class_t created_classes[CREATED_CLASS_CACHE];
static created_row_t *created_ring;
static volatile LONG64 created_row_cursor;
static volatile LONG created_armed, created_recording, created_rows_armed;
static int created_installed, created_restored;
static uint64_t created_original_word, created_patched_word;
static volatile LONG64 created_calls, created_noted, created_unreadable, created_pending_overflow,
        created_failures;
static uint64_t created_frames, created_assigned, created_retired, created_transient, created_other,
        created_excluded;
static uint64_t created_foreign_main, created_foreign_other, created_orphans, created_macro_unknown,
        created_rehash;
static uint64_t created_imported, created_duplicate, created_last_tick,
        created_digest = 0xcbf29ce484222325ULL;
static unsigned created_last_assigned, created_peak;
static const char *created_stage = "idle";
/* native_gate_created_load: notes made during the load (thread = thread ID). */
static created_note_t *created_load;
static volatile LONG created_load_armed, created_load_recording;
static volatile LONG64 created_load_noted, created_load_overflow;
static uint64_t created_load_candidates, created_load_foreign, created_load_assigned;
static unsigned created_load_threads;
static int created_load_done, created_load_skipped;

#include "determinism/creation/world_created/ids.h"
#include "determinism/creation/world_created/hook.h"
#include "determinism/creation/world_created/load_stacks.h"
#include "determinism/creation/world_created/notes.h"
#include "determinism/creation/world_created/resolve.h"
#include "determinism/creation/world_created/load.h"
#include "determinism/creation/world_created/capture.h"
#include "determinism/creation/world_created/install.h"
#include "determinism/creation/world_created/rows.h"
