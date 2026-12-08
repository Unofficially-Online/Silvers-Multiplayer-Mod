/* Runtime IDs: X4 hands out the same runtime component IDs on every client, from the snapshot load on.
 * IDs seed, hash and order much of the simulation; allocations that differ per client shifted all later IDs.
 * Set before the load: the free list starts at an agreed slot, nothing recycles, client-only stacks go local.
 * Turn on: native_gate_runtime_ids = true (slot 65536; 'observe' only reports), on in every session.
 * Limits: a simulation allocation on one client only still moves later IDs; the head reaching block 29 stops.
 * History: docs/native/history/runtime_ids.md */

/* How it works.
 * Every UniverseID comes from one free list of X4's AutoIDMap. Right before LoadGame the head moves to the
 * agreed slot and the list is cut after block 0; Remove's entry is wrapped so that a freed slot never comes
 * back. The head is then a plain counter, the same on every client while the allocations are. Two more lists
 * in the map's own blocks (31 ui, 30 view) take what only this client's view asks for, chosen by the
 * allocation's stack. At each gate boundary the next shared ID is read and folded into a digest. */

/* Entry points (callers in core/gate.c unless named; the lua_* ones in runtime_ids/runtime_ids_lua.h).
 *   rid_arm(base)                 lua_runtime_ids, UI thread, right before LoadGame
 *   rid_local_arm, rid_ui_elements_arm, rid_rows_arm, rid_removes_arm   their Lua calls, after rid_arm
 *   rid_assign(object, caller)    created_assign (world_created.h): every allocation, any thread
 *   rid_remove(map, id)           called by X4 through thunk slot 192 at Remove's entry: every free
 *   rid_seal()                    the first live frame, main thread; a failure stops (130)
 *   rid_frame(tick)               every gate boundary, MoveWorker joined: the next ID and the digest
 *   rid_restore()                 the stop
 *   rid_scope(open)               the player camera and UI frame modules: a call for this client's own view
 *   rid_site_route, rid_body_add, rid_body_clear, rid_load_effect_depth, rid_assign_observer
 *                                 tempzone_local, join_body and present_rng
 *   rid_status, rid_map_row, rid_caller_row, rid_row, rid_remove_row   the RUNTIME_IDS* rows */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua; joinable sessions also
 * tools/dev/native_gate_join_overlays.py).
 *   native_gate_runtime_ids              true (default; slot 65536), a slot number, or 'observe'
 *   native_gate_runtime_ids_barrier      true (default): the next ID joins the declared state
 *   native_gate_runtime_ids_local        true (default): the ui and view lists
 *   native_gate_runtime_ids_ui_elements  true (default): a UI element's attention change takes local IDs
 *   native_gate_guidance_local           true (default): determinism/creation/guidance_local.h
 *   native_gate_join_ids, native_gate_join_body_make   on in joinable sessions: a joiner's lists
 *   native_gate_runtime_ids_rows, _removes, _callers, native_gate_join_attn_states   diagnostic
 * Stop reason RID_STOP_REASON; the stage names why (ids_exhausted, local_exhausted, guidance_*, ...). */

/* Parts, in determinism/creation/runtime_ids/, in include order (each needs only the ones above it):
 *   sites.h    the site table: the stacks of client-only allocations
 *   map.h      caller table storage, the map's layout, the agreed head, the local lists' swap
 *   removes.h  removal rows (diagnostic)
 *   remove.h   Remove's hook, pins, install, and the arm
 *   local.h    the local lists: pins and building
 *   routes.h   routes: which list an allocation takes; allocating from a local list
 *   callers.h  the caller table (RUNTIME_IDS_CALLER)
 *   rows.h     rows per tick (diagnostic)
 *   assign.h   the allocation hook
 *   seal.h     seal, gate boundary, restore
 *   status.h   the status rows */

/* ---- X4's ID map (9.00 addresses; the build table maps later builds) and our limits ---- */

/* The Linux gate (linux/gate_runtime_ids.h) defines these for its executable, and its own patch. */
#ifndef RID_OWN_PLATFORM
#define RID_MAP X4_RVA_UNIVERSE_ID_MAP
#define RID_REMOVE_ENTRY 0xcbe70u
#define RID_REMOVE_THUNK 192u
#define RID_F_INSERTS 0x38
#define RID_F_LIVE 0x40
#define RID_F_FREE 0x44
#define RID_F_GENERATION 0x4c
#define RID_F_HEAD 0x50
#define RID_F_TAIL 0x54
#define RID_F_BLOCKS 0x58
#define RID_F_BLOCK1 0x60
#endif
#define RID_STOP_REASON 130u
#define RID_DEFAULT_BASE 0x10000u
#define RID_BASE_MAX 0x80000u
#define RID_BLOCK_LAST 0x100000u /* the last slot of block 0 */
#define RID_FREE_MIN 0x19000u    /* EnsureFreeSlots appends a block below this */
/* A diagnostic build may take deeper stacks and a larger table (-DRID_FRAMES=16u -DRID_CALLERS=8192u). */
#ifndef RID_CALLERS
#define RID_CALLERS 2048u
#endif
#ifndef RID_FRAMES
#define RID_FRAMES 8u
#endif
#define RID_STACK 62u
#define RID_BUCKETS 48u
#define RID_BLOCK_BYTES 0xaaaac0u  /* EnsureFreeSlots' block */
#define RID_BLOCK_LIMIT 29u        /* the head entering this block stops the gate */
/* SMem::Allocate(size, -, -, -, alignment): what the map's destructor frees */
#define RID_ALLOCATE 0x14b7140u
#define RID_LOCAL_UI_BLOCK 31u
#define RID_LOCAL_VIEW_BLOCK 30u
#define RID_LOCAL_MIN 1024u
/* ---- Records and state ---- */

enum {
    RID_OFF,
    RID_OBSERVE,
    RID_SET
};
enum {
    RID_ROUTE_SHARED,
    RID_ROUTE_UI,
    RID_ROUTE_VIEW,
    RID_ROUTES
};
typedef uint64_t (*rid_remove_fn)(void *, uint64_t);
/* An MD cue instance's ID carries the static cue's name, so rows of different cues on one stack count apart.
 * RID_CUE holds a name of up to 95 bytes; X4 9.00's longest is 76. */
#define RID_CUE 96u
#define RID_CUE_SANE 512u             /* a name this long or longer is not a name (CUE_PATH_NAME_MAX) */
#define RID_CUE_HANDLER 0xcaab18u     /* AssignNewID returns here, in the ScriptEventHandler constructor */
/* the constructor returns here, in MD::Cue_CreateInstance; rdi = the static cue */
#define RID_CUE_CREATE 0x1111aaau
#define RID_CUE_NAME 0xc8u /* the static cue's name, std::string (copied to the instance at +0xc8) */
/* An AI script context's ID carries the AI script's name, "ai.<name>". */
/* the constructor returns here, in AIScriptContext's constructor; rsi = the AI script */
#define RID_AI_CREATE 0x106321au
/* the AI script's name, std::string (ai_script_with: the context's +0xd8 is the script) */
#define RID_AI_NAME X4_OFF_AI_SCRIPT_NAME
typedef struct {
    uint64_t hash, count;
    uint32_t frames[RID_FRAMES];
    unsigned char phase, thread, route;
    char cue[RID_CUE];
} rid_caller_t;
typedef struct {
    uint64_t inserts;
    uint32_t live, free, head, tail, generation;
} rid_counts_t;
typedef struct {
    uint64_t allocs, frees;
    uint32_t head, tail, free;
} rid_local_t;
typedef struct {
    uint32_t head, tail, free;
} rid_fields_t;
typedef struct {
    uint32_t lo, hi, target;
    unsigned char route, ui_move;
} rid_site_t; /* return addresses lo..hi; target: the call that returns to lo */
static int rid_mode, rid_installed, rid_restored, rid_sealed;
static uint32_t rid_base, rid_head_before, rid_cut, rid_skipped, rid_below_base;
static rid_counts_t rid_before, rid_now;
static uint64_t rid_original_word, rid_patched_word, rid_digest, rid_frames_done, rid_next_id;
static uint64_t rid_map_sum, rid_map_min, rid_map_max, rid_load_sum;
static uint32_t rid_map_count, rid_map_generations, rid_load_count, rid_buckets[RID_BUCKETS];
static volatile LONG64 rid_failures, rid_dropped, rid_caller_overflow;
static volatile LONG rid_active;
static const char *rid_stage = "idle";
static rid_remove_fn rid_remove_native; /* tests only: replaces the thunk's original */
#ifndef RID_OWN_PLATFORM
static created_assign_fn rid_assign_native; /* tests only: the same for AssignNewID */
#endif
static void *(*rid_allocate_native)(size_t); /* tests only: replaces SMem::Allocate */
static volatile LONG pres_open; /* players/slots/pilot_present.h: its scope is open, on the UI thread */
#ifndef RID_OWN_PLATFORM
/* players/input/pilot_inputs.h: the stock dispatch of this client's presentation ids */
static volatile LONG uirep_dispatch_depth;
#endif
static volatile LONG rid_local_on, rid_probe_frame;
static volatile DWORD rid_scope_thread; /* the thread in a client-only view call, 0 none */
/* Inside an effect call before the first admitted frame (determinism/random/present_rng.h brackets
 * SpawnEffect): how many objects a load effect makes depends on the client, so before the seal such an
 * allocation takes its full stack, and one the table routes to the view list takes this client's own ID. */
static _Thread_local unsigned rid_load_effect_depth;
static int rid_local_built;
static rid_local_t rid_local[RID_ROUTES], rid_local_now[RID_ROUTES];
/* native_gate_join_attn_states: this thread's shared allocations take the joiner's load list (join_ids_route)
 * during the admission's native SetAttention calls, so the per-level state they rebuild (animation units)
 * leaves the session's next ID where it is. */
static __thread int join_ids_admit_load __attribute__((unused));
#ifndef RID_OWN_PLATFORM
/* session/join/join_ids.h (native_gate_join_ids): a hot joiner's load list, block 29, and the route of its
 * load's shared allocations. */
#define RID_JOIN_BLOCK 29u
static int join_ids_built;
static rid_local_t join_ids_list;
static volatile LONG join_ids_active;
static created_assign_fn join_ids_route(created_assign_fn shared, uint32_t caller);
#define RID_JOIN_ALLOCS ((unsigned long long)join_ids_list.allocs)
#else
#define RID_JOIN_ALLOCS 0ULL
#endif

#include "determinism/creation/runtime_ids/sites.h"
#include "determinism/creation/runtime_ids/map.h"
#include "determinism/creation/runtime_ids/removes.h"
#include "determinism/creation/runtime_ids/remove.h"
#include "determinism/creation/runtime_ids/local.h"
#include "determinism/creation/runtime_ids/routes.h"
#include "determinism/creation/runtime_ids/callers.h"
#include "determinism/creation/runtime_ids/rows.h"
#include "determinism/creation/runtime_ids/assign.h"
#include "determinism/creation/runtime_ids/seal.h"
#include "determinism/creation/runtime_ids/status.h"
