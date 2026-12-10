/* Pilot inputs, part: the record and window constants, the types, the module state, and what it
 * must know of modules included later (their failure flags, the UI replay's families). */

/* ---- Constants ---- */

#define PILOT_RECORD_BYTES 28u
#define PILOT_RECORD_VERSION 1u
#define PILOT_SLOTS 8u
#define PILOT_TICK_MAX 8388607u /* a window's last tick, CREATED_TICK_LIMIT: 77 hours at 30 ticks a second */
#define PILOT_RING 64u
#define PILOT_LOCAL_RING 32u
#define PILOT_DELAY_MIN 2u
#define PILOT_DELAY_MAX 30u
#define PILOT_SUPPRESS_LEAD 3u
#define PILOT_DOMAIN 0x50494c4f54315631ULL
#define PILOT_MODE_ASSIST 1u
#define PILOT_MODE_BOOST 2u
#define PILOT_MODE_TRAVEL 4u
#define PILOT_MODE_TARGET_UNMAPPED 8u
/* q0..q5 are the occupied ship's native requests as fractions of its Agent limits */
#define PILOT_MODE_REQUESTS 16u
#define PILOT_MODE_KNOWN 31u
#define PILOT_SOURCE_SCRIPT 1u
#define PILOT_SOURCE_WIRE 2u
/* The Agent's flight limits as the Steering clamp reads them: eight floats from here. */
#define PILOT_LIMITS 0x364u

/* ---- Types ---- */

typedef struct {
    unsigned char mode, buttons;
    uint16_t capture16;
    int16_t q[7]; /* Q15: x y z pitch yaw roll, then throttle */
    uint64_t target;
} pilot_record;
typedef struct {
    uint64_t saved, runtime;
    unsigned char *object, *agent, *solver;
    pilot_record record;
    unsigned resolved, driving, player, reversed;
    /* resolved once; no ship now; a ship built after a death (players/slots/pilot_death.h) */
    unsigned seen, dead, renewed;
    unsigned bare; /* a stock slot's hull without a flight of its own when first resolved (no NPC pilot) */
    /* where the last resolve stopped ("-": resolved); what the bare hull lacked */
    const char *why, *bare_why;
    unsigned char *found; /* this pass's registry answer for the runtime ID */
    volatile LONG64 applied[2];
} pilot_slot;
typedef struct {
    uint64_t tick;
    unsigned present;
    unsigned char bytes[PILOT_SLOTS][PILOT_RECORD_BYTES];
} pilot_staged;
typedef struct {
    uint64_t capture, apply;
    unsigned used;
    unsigned char bytes[PILOT_RECORD_BYTES];
} pilot_local;
typedef void *(*pilot_find_fn)(void *, uint64_t, unsigned);
typedef void (*pilot_controls_fn)(void);
/* X4's refresh (controller present): re-evaluate the PlayerController's input contexts. */
typedef void (*pilot_refresh_fn)(char);
/* X4's authority predicate: 1 = the pathing Agent, not the PlayerController, moves the ship. */
typedef unsigned char (*pilot_authority_fn)(void *);
/* X4's capture functions: a processed channel, assist, boost, travel, the PlayerController. */
typedef float (*pilot_value_fn)(void *, unsigned);
typedef unsigned char (*pilot_flag_fn)(void);
typedef unsigned char (*pilot_boost_fn)(void *, double);
typedef unsigned char (*pilot_travel_fn)(void *);
typedef void *(*pilot_controller_fn)(void *);

/* ---- State ---- */

/* The slots: written by the frame thread at the resolve; the pathing workers read them after the release. */
static pilot_slot pilot_slots[PILOT_SLOTS];
/* Staged records from the wire, and this client's own proposals: the UI thread writes both. */
static pilot_staged pilot_ring[PILOT_RING];
static pilot_local pilot_locals[PILOT_LOCAL_RING];
/* The config, set at arming. */
static unsigned pilot_slot_count, pilot_source, pilot_delay, pilot_suppress;
/* The delay that follows the step rate (players/input/pilot_early.h "follows"): pilot_delay is then that of
 * the record this step applies. A record captured now may have another (pilot_delay_for); a step may have
 * none (pilot_held). */
static unsigned (*pilot_delay_of)(uint64_t capture); /* NULL: pilot_delay for every record */
static int pilot_held;
static __attribute__((unused)) unsigned pilot_delay_for(uint64_t capture) {
    return pilot_delay_of ? pilot_delay_of(capture) : pilot_delay;
}
/* The window, the install and the parking (frame thread). */
static uint64_t pilot_start, pilot_stop, pilot_frames, pilot_frame_tick, pilot_original_word,
        pilot_patched_word;
static int pilot_armed, pilot_installed, pilot_restored, pilot_controls_owned, pilot_capture_checked,
        pilot_suppress_checked;
static uint32_t pilot_controls_base, pilot_controls_seen;
static unsigned pilot_controls_contexts, pilot_controls_flight, pilot_controls_authority = 2;
static LONG64 pilot_controls_retakes, pilot_controls_ui_passes, pilot_controls_refreshes, pilot_neutral;
static uint32_t *pilot_controls_counter_ptr;
static int pilot_controls_present;
static volatile LONG pilot_live;
/* Counters of the status row. */
static volatile LONG64 pilot_failures, pilot_open, pilot_restore_open, pilot_calls, pilot_frame_applied,
        pilot_frame_receipt, pilot_applied, pilot_receipt, pilot_missing, pilot_late, pilot_unresolved,
        pilot_no_solver, pilot_bad_limits, pilot_forced, pilot_staged_count, pilot_captures;
static const char *pilot_stage = "off";
/* Bit s-1: slot s is flown by stock piloting (players/input/pilot_stock.h). */
static unsigned pilot_stock_slots;

/* ---- What the pilot modules included later need here ---- */

static int pslot_failed; /* a slots 2..N invariant failed (players/slots/pilot_slots.h, stop reason 161) */
static int pres_failed; /* a presentation invariant failed (players/slots/pilot_present.h, stop reason 162) */
/* The pilot chair of slots 2..N (players/on_foot/pilot_foot_slots.h, stop reason 226). */
static int pchair_failed;
/* The NPC pilot at the seats of slots 2..N (players/slots/pilot_helm.h, stop reason 225). */
static int phelm_failed;
/* X4's move of a slot's player on foot, the fail-safe (players/slots/pilot_teleport.h, stop reason 222). */
static int ptele_failed;
static volatile LONG pres_open; /* its scope is open: a slot scope refuses (players/slots/pilot_slots.h) */
/* Ship death (players/slots/pilot_death.h, stop reason 163): armed, failed; then bit s-1 = slot s has no
 * ship, and this pass's lookup. */
static int pdeath_armed, pdeath_failed;
/* players/slots/pilot_death.h: slot 1's vehicle changes that are no death (spacesuit, then the seat). */
static int pveh_adopt_ok(uint64_t tick, const unsigned char *ship_now);
static int pveh_adopt(uint64_t tick, unsigned char *controller);
static void pveh_allow(uint64_t tick);
static const char *pveh_why;
static unsigned pdeath_dead;
static pilot_find_fn pdeath_find;
static void *pdeath_map;
static const void *pdeath_player;
#define PDEATH_HULL 0x280u /* Destructible hull, double */
#define PDEATH_HULL_EPSILON 1e-07 /* 518210's test for a hull at zero */
/* UI replay (presentation/ui/replay/ui_replay.h, stop reason 164): what the piloting path needs of it. */
enum {
    UIREP_FAMILY_TRAVEL = 1,
    UIREP_FAMILY_TARGET = 2,
    UIREP_FAMILY_ORDERS = 4,
    UIREP_FAMILY_AUTOPILOT = 8,
    UIREP_FAMILY_DOCK = 16,
    UIREP_FAMILY_WEAPONS = 32,
    UIREP_FAMILY_MISSILES = 64,
    UIREP_FAMILY_QUEUE = 128,
    UIREP_FAMILY_EVENTS = 256,
    UIREP_FAMILY_FLIGHT = 512,
    UIREP_FAMILY_TRADE = 1024, /* presentation/ui/menus/ui_trade.h */
    UIREP_FAMILY_MISSIONS = 2048, /* players/missions/ui_missions.h */
    UIREP_FAMILY_BUILD = 4096,
    UIREP_FAMILY_ASSETS = 8192, /* presentation/ui/menus/ui_build.h */
    UIREP_FAMILY_CONVERSATION = 16384, /* players/missions/ui_missions.h */
    /* players/factions/ui_faction.h (the last bit the guard's 16-bit 'covered' holds) */
    UIREP_FAMILY_FACTION = 32768,
    /* native_gate_ui_inventory_core.lua: Lua-run, op UIINV_OP_CLICK (no 'covered' bit) */
    UIREP_FAMILY_INVENTORY = 524288,
    UIREP_FAMILIES = 1023 | 1024 | 2048 | 4096 | 8192 | 16384 | 32768 | 524288
}; /* the implemented ones (bits and ops: docs/LOCKSTEP-REGISTRY.txt) */
static int uirep_armed, uirep_failed;
static unsigned uirep_families;
/* Inside slot 6; inside the slot 4 dispatch of presentation ids. */
static volatile LONG uirep_ui_depth, uirep_dispatch_depth;
static int uirep_pass(uint64_t tick);
static int uirep_frame(uint64_t tick, const char **why);
static void uirep_restore(void);
#ifndef X4MP_RUST_UI_REPLAY
static const char *uirep_why;
#else /* the Rust state as presentation/ui/replay/ui_replay/rust.h declares it, needed before it */
const char **x4uirep_state_uirep_why(void);
#define uirep_why (*x4uirep_state_uirep_why())
#endif
