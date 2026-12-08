/* Pilot stock, part: the record's format, X4's aim site, the types and the state the parts share. */

/* ---- The record ---- */

#define PSTK_STOP_REASON 155u
/* 5: the camera pick and the stall mark; 4: the aim assist bit sent with the manual bit (history). */
#define PSTK_VERSION 5u
#define PSTK_HEAD 43u
#define PSTK_EVENT 6u
#define PSTK_EVENTS_MAX 31u
/* 229: the section fits a 240-byte blob alone */
#define PSTK_BYTES_MAX (PSTK_HEAD + PSTK_EVENT * PSTK_EVENTS_MAX)
#define PSTK_FLAG_ACTIVE 1u   /* this tick ended with the capturing client's SPACE context active */
#define PSTK_FLAG_CURSOR 2u   /* the cursor values are X4's cursor steering outputs of this frame */
#define PSTK_FLAG_AIM 4u      /* the aim point (ship frame) and mouse steering flag of this frame */
#define PSTK_FLAG_VIEW 8u     /* the view of this frame: cockpit/floating bits, FOV factor, soft target */
/* primary fire held (only with native_gate_pilot_fire, players/slots/pilot_fire.h) */
#define PSTK_FLAG_FIRE 16u
/* secondary fire held (missiles: pilot fire and the UI replay's missile family) */
#define PSTK_FLAG_FIRE2 32u
/* the capturing player's camera pick, after the events: its bomb launcher aims by it (pilot_bomb) */
#define PSTK_FLAG_PICK 64u
/* the stall mark: PSTK_HITCH_MS or more since this client's last capture, no save between (cancels SETA) */
#define PSTK_FLAG_HITCH 128u
#define PSTK_FLAGS_KNOWN                                                                     \
    (PSTK_FLAG_ACTIVE | PSTK_FLAG_CURSOR | PSTK_FLAG_AIM | PSTK_FLAG_VIEW | PSTK_FLAG_FIRE | \
     PSTK_FLAG_FIRE2 | PSTK_FLAG_PICK | PSTK_FLAG_HITCH)   /* every bit of the flags byte */
/* the pick: the component's portable ID (8), the point (16), the vector (16), the distance (4) */
#define PSTK_PICK 44u
/* 23: a record with its pick stays in its blob */
#define PSTK_PICK_EVENTS_MAX ((PSTK_BYTES_MAX - PSTK_HEAD - PSTK_PICK) / PSTK_EVENT)
#define PSTK_HITCH_MS 1000u /* the relay's own stall report bound (native_gate_relay.py --stall-report-ms) */
#define PSTK_RING 64u
#define PSTK_DOMAIN 0x5053544f434b3156ULL /* "PSTOCK1V" */

/* ---- X4's aim site ---- */

#define PSTK_SHOOT_VTABLE 0x2b7d1a8u /* U::PlayerShootController */
#define PSTK_AIM_SLOT 21u
#define PSTK_AIM_RVA 0x7e8650u /* PlayerShootController::vfunc21 */
#define PSTK_AIM_ZONE_CLASS 0x6d
#define PSTK_AIM_NEUTRAL 1000.0f /* straight ahead (+z of the ship) [I] */

/* ---- Types ---- */

enum {
    PSTK_ACTION = 0,
    PSTK_STATE = 1,
    PSTK_RANGE = 2,
    PSTK_SPACE = 3,
    PSTK_KINDS = 4
};
enum {
    PSTK_LOCAL = 0,
    PSTK_REPLAY = 1,
    PSTK_REFUSE = 2
};
typedef struct {
    unsigned char kind;
    uint16_t id;
    uint32_t value;
} pstk_event; /* state/space 0|1, range float bits, action 0 */
typedef struct {
    unsigned char flags;
    uint16_t capture16;
    float cursor[3];
    float aim[3];
    unsigned char steer, view;
    float fov;
    uint64_t target;
    unsigned count;
    pstk_event events[PSTK_EVENTS_MAX];
    uint64_t pick;
    float pick_point[4], pick_vector[4], pick_distance; /* PSTK_FLAG_PICK */
    unsigned char has_ledger;
    uint32_t ledger;
} pstk_record; /* players/input/pilot_early.h */
typedef struct {
    uint64_t tick;
    unsigned length, present;
    unsigned char bytes[PSTK_BYTES_MAX];
} pstk_staged;
typedef struct {
    uint64_t capture, apply;
    unsigned length, used;
    unsigned char bytes[PSTK_BYTES_MAX];
} pstk_local;
/* X4's functions this module calls; pnat_use_image fills pstk_fn. */
typedef void (*pstk_handoff_fn)(void *, char); /* the controller takes the ship (controller, authority) */
typedef void (*pstk_release_fn)(void *); /* the controller lets the ship go */
typedef void (*pstk_event_fn)(void *); /* the player's Flight Started / Stopped events */
typedef float (*pstk_curve_fn)(void *, float); /* the mouse response curve */
/* PlayerShootController's aim, vtable slot PSTK_AIM_SLOT */
typedef unsigned char (*pstk_aim_fn)(void *, float *, float *, void *, void *, void *, float, float,
                                     unsigned char, unsigned char, unsigned char, unsigned char,
                                     unsigned char);
/* from's transform in to's frame (position, three axes) */
typedef void (*pstk_transform_fn)(void *, float *, void *, uint64_t);
typedef void **(*pstk_ship_fn)(void *, void **); /* the player's ship */
/* the camera's cursor ray point relative to a component */
typedef void (*pstk_ray_fn)(void *, float *, void *, uint64_t);
typedef struct {
    pstk_handoff_fn handoff;
    pstk_release_fn release;
    pstk_event_fn started, stopped;
    pstk_curve_fn curve;
    unsigned char (*authority)(void *); /* X4's authority predicate */
    pstk_aim_fn aim;
    pstk_transform_fn transform;
    pstk_ship_fn ship;
    pstk_ray_fn ray;
    /* the player's first PSTK_AIM_ZONE_CLASS ancestor */
    unsigned char *(*zone)(unsigned char *);
} pstk_fns;

/* ---- State ---- */

static pstk_fns pstk_fn;
static int pstk_capturing; /* this client records its own slot's input */
static unsigned pstk_slot; /* 1: the slot flown through the canonical player */
static unsigned pstk_capture_slot; /* the slot this client records (1 in slot-1 mode) */
static unsigned pstk_slot_mask; /* bit s-1: slot s is flown through the stock path */
static unsigned pstk_scope_slot; /* 2..N inside a slot scope (players/slots/pilot_slots.h), else 0 */
/* 1 while the gate's frame replays this step's records (players/input/pilot_native.h) */
static volatile LONG pstk_replay_phase;
static pstk_record pstk_build; /* the tick being captured */
static float pstk_cursor_live[3];
static int pstk_cursor_live_set, pstk_local_active = -1;
static float pstk_cursor_script[3];
static int pstk_cursor_scripted; /* test only: the next record's mouse steering (gate.pilot_stock_cursor) */
static pstk_staged pstk_ring[PILOT_SLOTS][PSTK_RING];
/* Slots 2..N: this tick's record, replayed in the slot's scope after the canonical update. */
typedef struct {
    uint64_t tick, hash;
    pstk_record r;
    unsigned flight, flight_known;
} pstk_slot_frame;
static pstk_slot_frame pstk_slot_frames[PILOT_SLOTS];
static pstk_local pstk_locals[PSTK_RING];
static float pstk_cursor_replay[3];
static uint64_t pstk_cursor_tick, pstk_capture_start, pstk_first_apply, pstk_frame_tick, pstk_frame_hash,
        pstk_settings;
static unsigned pstk_frame_events, pstk_flight, pstk_flight_known;
/* Counters of the status row; the *_unfocused ones are the focus rule's drops. */
static volatile LONG64 pstk_recorded, pstk_dropped, pstk_replayed, pstk_records, pstk_staged_count,
        pstk_space_local, pstk_space_replayed, pstk_cursor_calls, pstk_injected, pstk_overflows,
        pstk_max_events, pstk_unfocused, pstk_cursor_unfocused, pstk_aim_unfocused, pstk_local_unfocused;
/* The trigger of the record applied at each slot's last tick (native_gate_pilot_fire). */
static uint64_t pstk_fire_tick[PILOT_SLOTS];
/* Each slot's camera pick of the replayed tick (PSTK_FLAG_PICK, pilot_bomb): tick, portable ID (0 none). */
typedef struct {
    uint64_t tick, pick;
    float point[4], vector[4], distance;
} pstk_pick_state;
static pstk_pick_state pstk_picks[PILOT_SLOTS];
static unsigned char pstk_fire_on[PILOT_SLOTS], pstk_fire2_on[PILOT_SLOTS];
/* gate.ui_replay_missile_hold: a scripted secondary trigger for runs without people */
static int pstk_fire2_scripted;
/* Aim: the replayed sample of this tick, the vtable slot's state, counters. */
static float pstk_aim_replay[3];
static unsigned char pstk_aim_steer_replay;
static int pstk_aim_valid_replay, pstk_aim_installed;
static uint64_t pstk_aim_tick;
static volatile LONG pstk_aim_on;
static volatile LONG64 pstk_aim_calls, pstk_aim_replaced, pstk_aim_neutral, pstk_aim_samples,
        pstk_aim_sample_failures, pstk_aim_foreign, pstk_aim_scoped;

/* ---- Declared here, defined in parts and modules included later ---- */

static int pfire_armed; /* players/slots/pilot_fire.h */
static int pbomb_installed; /* players/slots/pilot_bomb.h: the bomb launchers by each slot's record */
static int pbomb_capture_pick(pstk_record *r);
static volatile LONG64 pbomb_pick_crowded;
static int pstk_focused(void);
static int pstk_aim_take(float aim[3], unsigned char *steer); /* the focus rule's aim */
/* Gun aim per player (players/input/pilot_aim.h): the steering byte's bits for manual aim and aim assist. */
#define PAIM_STEER_MANUAL 2u
#define PAIM_STEER_ASSIST 4u
static int paim_armed, paim_script_fire; /* the second: a scripted primary trigger for runs without people */
static int paim_take(unsigned slot, float aim[3], unsigned char *steer);
