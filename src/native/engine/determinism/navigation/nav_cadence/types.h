/* Nav cadence, part: the X4 facts, limits, modes and records the tests, nav_player.h, the Linux gate and the
 * Rust port share (included first by the umbrella and by the Rust shell). */

#ifndef NAV_CADENCE_OWN_PLATFORM
/* ---- X4 facts and the four branch sites ---- */

#define NAV_F_OWNER X4_OFF_NAVIGATION_CONTROLLER_OWNER
#define NAV_F_PROBE X4_OFF_NAVIGATION_CONTROLLER_PROBE
#define NAV_CADENCE_SITES 4u
#define NAV_CADENCE_PIN_A 0xea7866u
#define NAV_CADENCE_PIN_A_SIZE 0x147u
#define NAV_CADENCE_PIN_A_SHA "401b3a3662a733a64afb2c08769015bf2b8b8c4669845f72f6dcaa8fe92509ab"
#define NAV_CADENCE_PIN_B X4_NAVIGATION_CONTROLLER_UPDATE_PROBE_SCHEDULE
#define NAV_CADENCE_PIN_B_SIZE 0x87u
#define NAV_CADENCE_PIN_B_SHA "f6e8a6b73096312e4fc0974e88f230fb80f8028c9c03823c07d7a907967a0f06"
enum {
    NAV_CADENCE_OFF,
    NAV_CADENCE_FAR,
    NAV_CADENCE_EVERY,
    NAV_CADENCE_OBSERVE
};
/* One branch site: its RVA and its little-endian 2-byte values: original, 'far' (distant), 'every'. */
typedef struct {
    unsigned rva;
    uint16_t original, distant, every;
} nav_cadence_site_t;

/* [group: 0 fixture, 1 other] calls, then per block (params, probes)
 * refreshed/now/mid (0.5-1 s)/slow (1-2 s). */
typedef struct {
    uint64_t calls, refresh[2], now[2], mid[2], slow[2];
} nav_cadence_counts;

#define NAV_CADENCE_RING 4096u
typedef struct {
    uint64_t tick;
    double params, probe;
    int attention;
    uint32_t behaviour;
    unsigned char params_on, probe_on, probe_present, body, zone_scene, avoid;
} nav_cadence_state;
#define NAV_CADENCE_WATCH 128u /* the world-hash watch list (64) plus native_gate_nav_cadence_watch */
/* One NAV_CADENCE_ROW: a fixture actor (saved 0) or a watched ship (actor 0) and its state. */
typedef struct {
    unsigned actor;
    uint64_t saved;
    nav_cadence_state state;
} nav_cadence_ring_t;
#endif

/* Shared with the Linux gate: the deadline tables and the created tick of a created ID. */
#define NAV_PROBE_TABLE 65536u
#define NAV_CREATED_TICK_SHIFT 40u
#define NAV_CREATED_TICK_LIMIT 0x7fffffULL
