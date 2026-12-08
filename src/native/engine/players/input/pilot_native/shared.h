/* Pilot native, part: the stop reason, the X4 globals and functions it uses, the ids refused while live,
 * the types and the module state. */

/* ---- Stop reason, X4's globals and functions ---- */

#define PNAT_STOP_REASON 113u
#define PNAT_FLIGHT 0x2f4b828u /* flight control */
#define PNAT_CONTEXTS 0x2f4b829u /* PlayerController input contexts requested */
#define PNAT_COUNTER 0x2f4b7e4u /* control deactivation count */
#define PNAT_AUTOPILOT 0x2f4b7d8u
#define PNAT_HIGHWAY 0x6b661d0u
/* game option: vfunc33's Agent branch zeroes the setpoint every update */
#define PNAT_STOP_IN_MENU 0x2f4b9bfu
#define PNAT_THROTTLE_LOCK 0x38f4c31u
#define PNAT_INPUT 0x6cf1560u
#define PNAT_OPTIONS 0x6cf1520u
#define PNAT_CONFIG 0x6cf1538u
#define PNAT_UNIVERSE 0x3d198f8u
#define PNAT_UNIVERSE_NONE 0x3d196d8u
#define PNAT_CONTROLLER_KEY 0x3d196f0u
#define PNAT_PERSISTENT_NAME 0x2a6c098u /* "persistentmousesteering" */
#define PNAT_LEAD 0x2cbe7e8u /* double 0.5 */
#define PNAT_STEER_SAVED 0x38f4db6u
#define PNAT_DIRECT_SAVED 0x38f4db5u
#define PNAT_TIMERS 0x2f4b800u /* five doubles */
#define PNAT_SETPOINT 0x2f4b75cu
#define PNAT_AXIS_LAST 0x2f4b770u
#define PNAT_HOLD 0x2f4b778u
#define PNAT_BASE_SETPOINT 0x2f4b780u
#define PNAT_FULL_STOP 0x2f4b7d0u
#define PNAT_KEY_ACCEL 0x2f4b7fau
#define PNAT_KEY_DECEL 0x2f4b7fbu
#define PNAT_KEY_REVERSE 0x2f4b7fdu
#define PNAT_VTABLE 0x2c39488u
#define PNAT_AUTHORITY_RVA 0xd8dd50u
#define PNAT_CURSOR_RVA 0xd88a10u
#define PNAT_CURSOR_RESUME 0xd88a22u
#define PNAT_SPACE_RVA 0xd88710u
#define PNAT_ACTION_HANDLER 0xd86c80u
#define PNAT_STATE_HANDLER 0xd870b0u
#define PNAT_RANGE_HANDLER 0xd87f70u
#define PNAT_LINEAR 0x6db0u /* controller solver sub-objects */
#define PNAT_ANGULAR 0x13080u

/* ---- Ids refused while live ---- */

enum {
    PNAT_ACTION = 0,
    PNAT_STATE = 1,
    PNAT_RANGE = 2,
    PNAT_KINDS = 3
};
typedef struct {
    unsigned char kind;
    unsigned short id;
    const char *name;
} pnat_id;
/* Refused while live (every handler of the id). */
static const pnat_id pnat_blocked_ids[] = {
        /* One client must not pause, save or load: the session would stand still for everyone. */
        {PNAT_ACTION, 0x75, "PAUSE"},
        {PNAT_ACTION, 0x82, "QUICKSAVE"},
        {PNAT_ACTION, 0x83, "QUICKLOAD"},
        {PNAT_ACTION, 0xa0, "SAVEGAMEMENU"},
        {PNAT_ACTION, 0xa1, "LOADGAMEMENU"},
        {PNAT_ACTION, 0x12f, "TOGGLE_TRAVEL_MODE"},
        {PNAT_ACTION, 0xe1, "TOGGLE_SETA_MODE"},
        {PNAT_ACTION, 0x130, "TOGGLE_SCAN_MODE"},
        {PNAT_ACTION, 0x131, "TOGGLE_LONGRANGE_SCAN_MODE"},
        {PNAT_ACTION, 0xb3, "TOGGLE_AUTOPILOT"},
        {PNAT_ACTION, 0xdd, "TOGGLE_FLIGHT_ASSIST"},
        {PNAT_ACTION, 0x13f, "TOGGLE_GUIDANCE"},
        {PNAT_ACTION, 0xaf, "DOCK_ACTION"},
        {PNAT_ACTION, 0xd3, "UNDOCK"},
        {PNAT_ACTION, 0x115, "GET_UP"},
        {PNAT_ACTION, 0x133, "DEPLOY_COUNTERMEASURE"},
        {PNAT_ACTION, 0x148, "TOGGLE_TURRET_ACTIVE"},
        {PNAT_ACTION, 0x149, "TOGGLE_DRONE_LAUNCH"},
        {PNAT_ACTION, 0x157, "SQUAD_ATTACK_TARGET"},
        {PNAT_ACTION, 0x158, "SQUAD_RESUME_ASSIGNMENT"},
        {PNAT_ACTION, 0x159, "DEPLOY_SATELLITE"},
        {PNAT_ACTION, 0x15a, "DEPLOY_NAVBEACON"},
        {PNAT_ACTION, 0x15b, "DEPLOY_RESOURCEPROBE"},
        {PNAT_ACTION, 0x15c, "DEPLOY_MINE"},
        {PNAT_ACTION, 0x15d, "DEPLOY_LASERTOWER"},
        {PNAT_ACTION, 0x15e, "REPEAT_DEPLOYMENT"},
        {PNAT_ACTION, 0x15f, "REPEAT_CIVILIAN_DEPLOYMENT"},
        {PNAT_ACTION, 0x160, "REPEAT_MILITARY_DEPLOYMENT"},
        {PNAT_ACTION, 0x179, "TOGGLE_COVER"},
        {PNAT_ACTION, 0x17d, "TOGGLE_STANCE"},
        {PNAT_ACTION, 0x176, "TOGGLE_REDUCED_SPEED_MODE"},
        {PNAT_ACTION, 0x122, "DEBUG_FEATURE_3"},
        {PNAT_ACTION, 0x123, "DEBUG_FEATURE_4"},
        {PNAT_ACTION, 0x8, "CYCLE_NEXT_PRIMARY_WEAPONGROUP"},
        {PNAT_ACTION, 0x9, "CYCLE_PREV_PRIMARY_WEAPONGROUP"},
        {PNAT_ACTION, 0xa, "CYCLE_NEXT_SECONDARY_WEAPONGROUP"},
        {PNAT_ACTION, 0xb, "CYCLE_PREV_SECONDARY_WEAPONGROUP"},
        {PNAT_ACTION, 0x8b, "SELECT_PRIMARY_WEAPONGROUP_1"},
        {PNAT_ACTION, 0x8c, "SELECT_PRIMARY_WEAPONGROUP_2"},
        {PNAT_ACTION, 0x8d, "SELECT_PRIMARY_WEAPONGROUP_3"},
        {PNAT_ACTION, 0x8e, "SELECT_PRIMARY_WEAPONGROUP_4"},
        {PNAT_ACTION, 0x8f, "SELECT_PRIMARY_WEAPONGROUP_5"},
        {PNAT_ACTION, 0x90, "SELECT_PRIMARY_WEAPONGROUP_6"},
        {PNAT_ACTION, 0x91, "SELECT_PRIMARY_WEAPONGROUP_7"},
        {PNAT_ACTION, 0x92, "SELECT_PRIMARY_WEAPONGROUP_8"},
        {PNAT_ACTION, 0x93, "SELECT_PRIMARY_WEAPONGROUP_9"},
        {PNAT_ACTION, 0x94, "SELECT_PRIMARY_WEAPONGROUP_10"},
        {PNAT_ACTION, 0x95, "SELECT_SECONDARY_WEAPONGROUP_1"},
        {PNAT_ACTION, 0x96, "SELECT_SECONDARY_WEAPONGROUP_2"},
        {PNAT_ACTION, 0x97, "SELECT_SECONDARY_WEAPONGROUP_3"},
        {PNAT_ACTION, 0x98, "SELECT_SECONDARY_WEAPONGROUP_4"},
        {PNAT_ACTION, 0x99, "SELECT_SECONDARY_WEAPONGROUP_5"},
        {PNAT_ACTION, 0x9a, "SELECT_SECONDARY_WEAPONGROUP_6"},
        {PNAT_ACTION, 0x9b, "SELECT_SECONDARY_WEAPONGROUP_7"},
        {PNAT_ACTION, 0x9c, "SELECT_SECONDARY_WEAPONGROUP_8"},
        {PNAT_ACTION, 0x9d, "SELECT_SECONDARY_WEAPONGROUP_9"},
        {PNAT_ACTION, 0x9e, "SELECT_SECONDARY_WEAPONGROUP_10"},
        {PNAT_ACTION, 0x141, "CYCLE_NEXT_ACTIVE_WEAPON_AMMO"},
        {PNAT_ACTION, 0x147, "SCAN_ACTION"},
        {PNAT_ACTION, 0x81, "COMM_ACTION"},
        {PNAT_ACTION, 0x16c, "TELEPORT_ACTION"},
        {PNAT_ACTION, 0x16d, "ADDON_DETAILMONITOR_TELEPORT"},
        {PNAT_ACTION, 0xd0, "ADDON_DETAILMONITOR_A_SHIFT"},
        {PNAT_ACTION, 0x142, "ADDON_DETAILMONITOR_TRAVELMODE"},
        {PNAT_ACTION, 0x143, "ADDON_DETAILMONITOR_SETA"},
        {PNAT_ACTION, 0x107, "ADDON_DETAILMONITOR_REMOVE_ORDER"},
        {PNAT_STATE, 0x11, "BOOST"},
        {PNAT_STATE, 0x18, "FIRE_PRIMARY_WEAPON"},
        {PNAT_STATE, 0x19, "FIRE_SECONDARY_WEAPON"},
        {PNAT_STATE, 0x30, "FIRE_PRIMARY_WEAPON_AT_CURSOR"},
        {PNAT_STATE, 0x31, "FIRE_SECONDARY_WEAPON_AT_CURSOR"},
        {PNAT_STATE, 0x50, "LOOTMAGNET"},
        {PNAT_STATE, 0x85, "SUSPEND_FLIGHT_ASSIST"},
        {PNAT_STATE, 0x5b, "MATCH_SPEED"},
        {PNAT_RANGE, 0x11, "FIRE_PRIMARY_WEAPON"},
        {PNAT_RANGE, 0x12, "FIRE_SECONDARY_WEAPON"},
        {PNAT_RANGE, 0x13, "FIRE_PRIMARY_WEAPON_AT_CURSOR"},
        {PNAT_RANGE, 0x14, "FIRE_SECONDARY_WEAPON_AT_CURSOR"}};
#define PNAT_BLOCKED_COUNT (sizeof(pnat_blocked_ids) / sizeof(*pnat_blocked_ids))

/* ---- Types, and the vtable slots routed ---- */

typedef struct {
    void (*refresh)(char); /* d9cc30 */
    void *(*controller)(void *); /* 9fc550 */
    unsigned char (*option)(void *, const char *, unsigned char); /* 1265960 */
    void (*steer_mode)(void *, char); /* dd030 */
    void (*steer_direct)(void *, char); /* dd080 */
    void (*steer_reset)(void *, char); /* ddb60 */
    void (*throttle)(float, char, char, char); /* d88fe0 */
    void (*match_reset)(void); /* d97b50 */
    void (*state_handler)(int, unsigned char); /* d870b0 */
    void (*range_handler)(int, float); /* d87f70 */
    void (*space_original)(int, unsigned char); /* d88710 */
    void (*cursor_original)(void *); /* trampoline into d88a10 */
    int (*time)(double *); /* game time of this thread (TLS +0x300) */
} pnat_fns;
typedef struct {
    unsigned rva;
    void *target;
    unsigned char expected[16];
    unsigned __int128 original, patched;
    int installed;
} pnat_patch;
typedef struct {
    uint64_t tick;
    unsigned kind, id;
    int value;
} pnat_refusal;
#define PNAT_REFUSAL_RING 64u
#define PNAT_SLOTS_ROUTED 3u
static const unsigned pnat_vf_slots[PNAT_SLOTS_ROUTED] = {6, 7, 10};
static const unsigned pnat_vf_originals[PNAT_SLOTS_ROUTED] = {0xd8a680, 0xd8b3e0, 0xd8b790};
static const unsigned pnat_vf_bases[PNAT_SLOTS_ROUTED] = {0xea5a70, 0xea6280, 0xea66c0};

/* ---- State ---- */

static int pilot_device_armed; /* players/input/pilot_device.h (tentative definition) */
/* The image and X4's functions: tests replace both (pnat_use_image). */
static unsigned char *pnat_base;
static pnat_fns pnat_fn;
/* Mode and lifecycle: set at arming on the UI thread; stage and failure by the frame thread. */
static int pnat_armed, pnat_capture_requests, pnat_installed, pnat_restored = 1, pnat_pins_checked,
                                                              pnat_failed;
enum {
    PNAT_MODE_NATIVE = 1,
    PNAT_MODE_STOCK = 2
};
static unsigned pnat_mode; /* set when armed */
static volatile LONG pnat_live;
static const char *pnat_stage = "off", *pnat_fail_stage;
static uint32_t pnat_block_bits[PNAT_KINDS][16];
/* What the install found, held for every pass's check (frame thread). */
static unsigned char *pnat_controller, *pnat_ship, *pnat_input;
static void **pnat_vector_entry;
__attribute__((used)) static void *volatile pnat_route_controller; /* read by the routers (routers.h) */
__attribute__((used)) static void *pnat_vf_orig[PNAT_SLOTS_ROUTED], *pnat_vf_base[PNAT_SLOTS_ROUTED];
__attribute__((used)) static volatile LONG64 pnat_vf_hits[PNAT_SLOTS_ROUTED];
__attribute__((used)) static void *pnat_cursor_resume;
static int pnat_vf_installed[PNAT_SLOTS_ROUTED];
/* (6) This tick's requests of the PlayerController: written by the pathing workers. */
static float pnat_req_values[6];
static unsigned pnat_req_mask;
static uint64_t pnat_req_tick;
/* (4) The refusal log: written by the dispatchers, drained by gate.pilot_native_refusals. */
static pnat_refusal pnat_refusals[PNAT_REFUSAL_RING];
static unsigned pnat_refusal_head, pnat_refusal_tail;
static unsigned char pnat_range_active[64];
/* Fire inputs refused while live still set the record's trigger bits: 0..3 primary, 4..7 secondary.
 * Cleared when SPACE leaves. */
static unsigned char pnat_fire_held[8];
/* Seen at the last pass, for the status row (2: not seen yet). */
static unsigned pnat_natural = 2, pnat_flight_seen = 2, pnat_assist = 2, pnat_stop_in_menu = 2;
/* Counters of the status row. */
static volatile LONG64 pnat_auth_routed, pnat_auth_natural, pnat_auth_override, pnat_space_on, pnat_space_off,
        pnat_cursor_calls, pnat_windows, pnat_dispatched[PNAT_KINDS], pnat_refused, pnat_refusal_dropped,
        pnat_wrapped, pnat_req_calls, pnat_req_records, pnat_ui_passes, pnat_passes, pnat_async_failures;
