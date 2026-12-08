/* Pilot slots: players 2..N fly their ships through X4's own player code, the same on every client.
 * X4 has one player. Each slot k gets its own player object P_k and PlayerController C_k, and X4's
 * player control path runs for it inside a slot scope: the player block and the universe's player are
 * slot k's, and every byte is back at the exit. Outside its scope C_k answers from slot k's last values.
 * Turn on: native_gate_pilot_stock_slots = 'all' (session default; needs native_gate_pilot_stock).
 * Limits: only the frame thread opens a scope, never nested. History: docs/native/history/pilot_slots.md */

/* How it works.
 * Take-2: X4's factory makes P_k, never connected to the world tree. Take-1: in scope k the ship's own
 * take-control makes C_k as for X4's player; C_k gets a private copy of the PlayerController vtable.
 * Every frame slot k's records replay in scope k after slot 1's, and X4's re-pointed update call runs
 * C_k's update in scope k after the canonical one. The copy runs C_k's upkeep, docking and contact entries
 * in scope k and answers its getters outside from slot k's last values. Stop+1: C_k released in scope k. */

/* Entry points (frame thread unless named; callers in players/input/pilot_native.h unless named).
 *   pslot_pins, pslot_use_image, pslot_arm_using   arming, UI thread, before the first tick
 *   pslot_pass(tick)             every pass: construct at take-2, seat at take-1, then the live checks
 *                                and the per-player passes; the release at stop+1
 *   pslot_replay(tick)           every pass, after slot 1's replay: each seated slot's records in its scope
 *   pslot_restore()              the session's stop
 *   pslot_stop_deferred()        core/gate.c's tick gate: a stop found off the frame thread lets frames run
 *   pslot_update, pslot_lookup   X4: the re-pointed calls in UniverseFrameUpdate, every frame
 *   pslot_ctl_end(controller)    X4: the PlayerController destructor's entry, any thread
 *   phud_started, phud_stopped   X4: the dispatch of the two flight control events, the UI's delivery
 *   pslot_vf*, routes, thunks    X4: calls through C_k's vtable copy, any thread
 *   pslot_authority              pilot_native's authority patch, any thread
 *   pslot_enter, pslot_leave     about 20 modules: around X4 calls that must run as slot k
 *   pslot_call_begin/end, pslot_scope_begin   mission_owners, pilot_inputs: one call in slot k's scope
 *   pslot_can_enter, pslot_ship_dying   on_foot modules, pilot_teleport: may a scope open, is a ship dying
 *   pslot_construct, pslot_seat, pslot_seat_ship, pslot_release, pslot_retire
 *                                seat changes: pilot_death, pilot_foot_slots, pilot_teleport, pilot_join,
 *                                pilot_start, pilot_helm
 *   pslot_canonical_vtable, pslot_vtable_is_copy   about ten readers that must see X4's own vtable
 *   pslot_alloc_page()           about 20 modules at install: a page within rel32 of the call site
 *   phud_edge(slot, active, now)   pilot_stock: this client's own slot's replayed SPACE edge
 *   pslot_status, pslot_refusal_text, pslot_callers_text   pilot_stock's status row; gate.pilot_why and
 *                                gate.pilot_stock_callers (pilot_inputs_lua.h, pilot_slots_lua.h)
 *   pslot_post_name, pslot_post_index   pilot_slots_lua, pilot_join_modules, pilot_start: posts by name
 *   pslot_bank_u8, pslot_own_player   pilot_stock: a byte of slot k's stored bank, its player
 *   vpl_slot_*                   pilot_foot: slot k's player, ship and controller while seated */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_stock_slots           'all' (default): every slot is a stock slot; needs pilot_stock
 *   native_gate_pilot_slots_post            true (default): ship k's pilot post holds P_k in scope k;
 *                                           2 'held' (an experiment, off): also while P_k is at its controls
 *   native_gate_pilot_slots_room_attention  true (default): players/slots/pilot_room_attention.h
 *   native_gate_pilot_first_stores          a diagnostic (off); tools/build_play_overlay.py sets it in games
 *                                           with join slots open: an absent slot's first store at the take
 *   native_gate_pilot_seat_live_pose        a diagnostic (off): a late seat reads its ship's pose live
 *   native_gate_pilot_slots_registry        a diagnostic (off): gate.pilot_slots_registry, pilot_slots_lua.h
 *   native_gate_runtime_ids                 true (default): its set mode gives each step its join range
 *   native_gate_pilot_foot_slots, native_gate_pilot_chair, native_gate_pilot_helm
 *                                           true (defaults): their own modules, called at the seats
 * Stop: PSLOT_STOP_REASON (161); the why names the failed step ("take_controller", "drive_leave:parent"). */

/* Parts, in include order; each needs only the ones above it.
 *   pilot_slots/join_ranges.h     the runtime ID ranges of the steps that build P_k, for a joiner
 *   pilot_slots/vtable_copy.h     the routes of slots 6/7/10, the PlayerController branches, the thunks
 *   pilot_slots/x4_needs.h        the pins, and X4's functions the slots call
 *   pilot_slots/pilot_post.h      ship k's pilot post holds P_k inside scope k
 *   pilot_slots/scope.h           the slot scope: the store's exchange, the exit's checks, enter and leave
 *   pilot_slots/wrapped_calls.h   X4's calls through C_k's vtable copy; a call from another slot's scope
 *   pilot_slots/update.h          the seated slots' updates, where X4 runs its own player's
 *   pilot_slots/construct.h       P_k's construction, its seat pointers and their end
 *   pilot_slots/seat.h            a seat: the take of the ship's controls, posts, saved starts, late seats
 *   pilot_slots/hud_events.h      the flight control events for this client's own slot's HUD
 *   pilot_slots/controller_end.h  X4 ends a slot's controller at a docking: in the slot's scope
 *   pilot_slots/hooks.h           the near page, the call sites in and out, the take-1 seat pass
 *   pilot_slots/lifecycle.h       release, the caller table, the pass's checks, the pass, the replay, arming
 *   pilot_slots/status.h          the slots' part of the status row */

/* ---- X4's player controller ---- */
#define PSLOT_STOP_REASON 161u
#define PSLOT_CALL_SITE 0x9fe2d7u           /* call d95180 in U::UniverseFrameUpdate */
#define PSLOT_UPDATE_RVA 0xd95180u          /* the PlayerController update */
#define PSLOT_VTABLE 0x2c39488u             /* U::PlayerController */
#define PSLOT_VT_SLOTS 71u                  /* slots of the PlayerController vtable */
#define PSLOT_TAKE 1074u                    /* ship vtable: take control (Defensible::vfunc1074) */
#define PSLOT_RELEASE 1075u                 /* ship vtable: release control (Ship::vfunc1075) */
#define PSLOT_TAKE_RVA 0x4ed040u
#define PSLOT_RELEASE_RVA 0x7e1f10u
#define PSLOT_IS_CLASS 573u                 /* component vtable +0x11e8 */
#define PSLOT_ROOM 0x410u                   /* the ship's cockpit room (716670) */
#define PSLOT_ROOM_CLASS 0x19
#define PSLOT_CONTROLLER_CLASS 0x2f
#define PSLOT_POST 0x38f4de8u /* pilot post definition (runtime): its +0x1b0 is the vector index */
#define PSLOT_PILOT_POSITION 0x395cdb0u /* pilot control position (runtime) */
#define PSLOT_VEC_MAX 64u /* entries of a seat's controlled-object vector */
/* The player block's classes a scope exchanges (players/slots/virtual_players.h). */
#define PSLOT_CLASSES ((1u << VPL_SIM) | (1u << VPL_DEVICE) | (1u << VPL_LOCAL))
#define PSLOT_RETIRED 8u /* controllers kept per slot after their ships died */

/* ---- The slot ---- */

/* C_k's vtable copy: the routes of slots 6/7/10 (read at vptr-0x28..-0x18), a spare word, X4's object
 * locator, then the slots. */
typedef struct {
    void *route[3];
    void *spare;
    void *col;
    void *slots[PSLOT_VT_SLOTS];
} pslot_vt;
typedef struct {
    /* P_k, its seated ship, the room it sits in, and C_k (NULL while it has none). */
    unsigned char *player, *ship, *room, *controller;
    uint64_t runtime; /* the seated ship's ID (pilot_death asks the registry about it) */
    /* P_k's own controlled-object vector while seated; the seat's, ship k at the pilot post's index. */
    void *saved_vector[3], *vector[PSLOT_VEC_MAX];
    unsigned post, length; /* the pilot post's index; the store's length */
    unsigned char store[VPL_BLOCK_MAX]; /* slot k's player block while outside its scope */
    unsigned char authority; /* the global part of d8dd50 at the last scope exit */
    unsigned char assist[2], agent_mode, no_highway; /* slots 49 (0 and 1), 50 and 23 at the last exit */
    float throttle; /* slot 14: the smoothed throttle at the last scope exit */
    int seated, released, roomless; /* roomless: P_k's parent is the ship itself */
    int walking; /* on foot (pilot_foot_slots): seated for the scope, no controller */
    unsigned char *walk_room; /* on foot in another room than its seat's: P_k's parent there */
    int docked, dock_checked; /* in its seat of a docked ship: no controller; checked by the next pass */
    int at_post; /* at a secondary post of its ship: its control position, with docked set; 0 none */
    unsigned char *aboard; /* at_post on another ship of its faction (another player's); NULL its own */
    /* The first seat's store: every later seat starts from it (a suit, the way home, a respawn). */
    unsigned char first[VPL_BLOCK_MAX];
    unsigned first_length;
    unsigned auth_parts; /* the global parts at the last exit: 1 autopilot, 2 flight, 4 assist, 8 highway */
    /* Controllers that stayed with their dying ships under this vtable copy (pilot_death). */
    void *retired[PSLOT_RETIRED];
    unsigned retired_next;
    pslot_vt vt;
    /* Counters for the status row. */
    volatile LONG64 scopes, updates, upkeep, environment, owner, replays, refused;
} pslot_slot;
/* X4's functions the slots call (set by pslot_use_image). */
typedef struct {
    void (*update)(void *, double); /* d95180 */
    void (*upkeep)(void *, double); /* vfunc33 d97e80 */
    void (*environment)(void *, void *, void *); /* vfunc34 d98e50 */
    void (*owner)(void *, void *, void *, void *); /* vfunc35 d9cdb0 */
    void (*change)(void *, void *, void *, char); /* vfunc36 d98de0 */
    void (*take)(void *), (*release)(void *); /* ship vtable 1074/1075: 4ed040, 7e1f10 */
    void *original[3], *agent[3], *player[3]; /* vfunc 6/7/10 */
} pslot_fns;
static pslot_fns pslot_fn;
/* Where P_k is by its upward pointer: its seat's room, or the room a walking slot went to. */
static unsigned char *pslot_at(const pslot_slot *s) {
    return s->walk_room ? s->walk_room : s->room;
}

/* ---- The slots ---- */

/* [k] for slot k = 2..N (frame thread; counters Interlocked; vt read by X4 on any thread). */
static pslot_slot pslots[PILOT_SLOTS + 1];
/* The slots' life (frame thread; arming on the UI thread before tick 1). */
static int pslot_armed, pslot_hook_installed, pslot_pins_checked;
static unsigned pslot_mask; /* slots 2..N (bit s-1), as pstk_slot_mask */
static const char *pslot_stage = "off", *pslot_why = "-";
static unsigned char *pslot_page, *pslot_p1; /* our near page; slot 1's player, the canonical one */
static unsigned char pslot_site_original[5], pslot_site_patched[5]; /* the call site's bytes */
static uint64_t pslot_update_tick, pslot_scope_hash; /* the last update's tick; the block's hash at entry */
static unsigned char pslot_g1; /* the canonical controller's predicate while a scope is open */
static volatile LONG64 pslot_updates, pslot_hook_calls;
static volatile LONG64 pslot_canonical_gone; /* entries while the latched canonical controller was gone */
/* Read and written by the naked thunks and routes: plain globals with fixed names. */
__attribute__((used)) static volatile LONG pslot_in_scope;
__attribute__((used)) static volatile LONG64 pslot_route_hits[3], pslot_getter_in[PSLOT_VT_SLOTS],
        pslot_getter_out[PSLOT_VT_SLOTS], pslot_getter_render[PSLOT_VT_SLOTS];
/* Who calls a stock entry outside the scope while simulating: a ring of (return address, slot)
 * written by the thunks, drained into a table every pass (PILOT_STOCK_CALLERS). */
#define PSLOT_CALLER_RING 1024u
#define PSLOT_CALLER_TABLE 256u
__attribute__((used)) static struct {
    uint64_t address, slot;
} pslot_caller_ring[PSLOT_CALLER_RING];
__attribute__((used)) static volatile LONG pslot_caller_head;
static unsigned pslot_caller_tail, pslot_callers;
static struct {
    unsigned slot, rva;
    uint64_t count;
} pslot_caller_table[PSLOT_CALLER_TABLE];
static uint64_t pslot_caller_dropped;
/* X4's entries behind the thunks, and where the PlayerController branches go on (both read by the asm). */
__attribute__((used)) static void *pslot_getter_orig[PSLOT_VT_SLOTS];
__attribute__((used)) static void *pslot_player_resume[3];
static const unsigned pslot_routed[3] = {6, 7, 10}; /* the slots with a route */

#include "players/slots/pilot_slots/join_ranges.h"
#include "players/slots/pilot_slots/vtable_copy.h"
#include "players/slots/pilot_slots/x4_needs.h"
#include "players/slots/pilot_slots/pilot_post.h"
#include "players/slots/pilot_slots/scope.h"
#include "players/slots/pilot_slots/wrapped_calls.h"
#include "players/slots/pilot_slots/update.h"
#include "players/slots/pilot_slots/construct.h"
#include "players/slots/pilot_slots/seat.h"
#include "players/slots/pilot_slots/hud_events.h"
#include "players/slots/pilot_slots/controller_end.h"
#include "players/slots/pilot_slots/hooks.h"
#include "players/slots/pilot_slots/lifecycle.h"
#include "players/slots/pilot_slots/status.h"
