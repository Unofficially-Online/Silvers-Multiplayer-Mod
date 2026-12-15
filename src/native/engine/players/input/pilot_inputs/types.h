/* Pilot inputs, part: record and window constants, types and callback signatures. */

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

#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: the shell defines these records from the Rust layouts */
typedef struct {
    unsigned char mode, buttons;
    uint16_t capture16;
    int16_t q[7]; /* Q15: x y z pitch yaw roll, then throttle */
#ifdef X4_RUST_BRIDGE /* the generated layout checks read the padding by its Rust name; the C-only build keeps C's */
    unsigned char pad[6];
#endif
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
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: the shell's typedef (c_api.rs pdeath_find) */
typedef void *(*pilot_find_fn)(void *, uint64_t, unsigned);
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* only the C module calls these */
typedef void (*pilot_controls_fn)(void);
#endif
/* C users: this module and players/input/pilot_native/pass.h */
#if !defined(X4MP_RUST_PILOT_INPUTS) || !defined(X4MP_RUST_PILOT_NATIVE)
/* X4's refresh (controller present): re-evaluate the PlayerController's input contexts. */
typedef void (*pilot_refresh_fn)(char);
/* X4's authority predicate: 1 = the pathing Agent, not the PlayerController, moves the ship. */
typedef unsigned char (*pilot_authority_fn)(void *);
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* only the C module calls these */
/* X4's capture functions: a processed channel, assist, boost, travel, the PlayerController. */
typedef float (*pilot_value_fn)(void *, unsigned);
typedef unsigned char (*pilot_flag_fn)(void);
typedef unsigned char (*pilot_boost_fn)(void *, double);
typedef unsigned char (*pilot_travel_fn)(void *);
typedef void *(*pilot_controller_fn)(void *);
#endif
