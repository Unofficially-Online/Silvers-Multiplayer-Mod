/* Anim clock, part: X4's code, its pins and the state every part shares. */

/* ---- X4 code and pins ---- */

/* The site's defines stay above its original bytes: the build table takes the bytes' address from them. */
#define ANIMC_SITE 0x1165f91u /* xor r8d,r8d; mov dl,1 before call [rax+0x30] at 0x1165f96 */
#define ANIMC_BACK 0x1165f99u /* after that call: test al,al */
#define ANIMC_PAGE 0x1000u
/* The stub leaves no frame of its own, so a stack walk from inside the advance sees exactly X4's frames. */
#define ANIMC_STUB_AT 0x20u
static const unsigned char animc_site_original[5] = {0x45, 0x33, 0xc0, 0xb2, 0x01};
static const struct {
    unsigned rva, size;
    const char *sha;
} animc_pins_list[] = {
        {0x1169f40u, 0x11fu,
         "11c942560e4ed48c37359c5a7ad7a2f1ec93fc2d6e3f84adf0897e0e004626bc"}, /* SequenceControlUnit slot 6 */
        {0x116a1f0u, 0xf0u,
         "da33857741236e436b681519d58ec49f58a6c48f3a9ec4e6b7ff220cf7b9db61"}, /* set-state */
        {0x1165930u, 0x130u,
         "f18898aa0c4f3b552327df91ccb5c146719c394d3c5d1052e9523bde14c5a151"}}; /* the stage queue */
/* U::Weapon, U::Turret, U::MissileTurret, U::MissileLauncher, U::BombLauncher: primary vtables, as
 * session/join/join_world.h's SHOOT set */
static const uint32_t animc_weapon_vt[ANIMC_WEAPONS] = {0x2b68278u, 0x2b6e910u, 0x2b00620u, 0x2b02988u,
                                                        0x2b5fce8u};
/* presentation/render/anim_listeners.h: what a client draws samples it (render, camera, cache build) */
static unsigned animl_local_context(void);

/* ---- State ---- */

/* Arming and the patches: UI thread at arming, the stop. */
static int animc_armed, animc_installed;
static const char *animc_why = "-", *animc_check_why = "-";
static unsigned char *animc_page;
static unsigned char animc_patched[5];
/* Counters of the status row: any sampler thread, interlocked. */
static volatile LONG64 animc_calls, animc_earlier, animc_later, animc_same, animc_native, animc_held,
        animc_local, animc_local_events, animc_events_passed;
static volatile LONG64 animc_catchups, animc_caught, animc_picks, animc_picks_local;
static volatile LONG64 animc_forwarded, animc_loops_skipped;
/* The catch-up before due events; off while bays and production modules are held. */
static int animc_catch_up_on;
static unsigned (*animc_local_test)(void); /* tests: the context */
/* native_gate_anim_clock_present: the render pass inside a presentation scope is drawn too. */
static int animc_present_render;
/* The held samples' rows: the first of each (unit, end) pair with listeners waiting, at most ANIMC_HOLD_RING
 * a session. Any sampler thread writes; the hold lock guards the recent pairs. */
static animc_hold_row *animc_hold_ring;
static volatile LONG64 animc_hold_rows;
static struct {
    void *unit;
    uint64_t end_bits;
} animc_hold_recent[ANIMC_HOLD_RECENT];
static unsigned animc_hold_next;
static CRITICAL_SECTION animc_hold_lock;
static volatile LONG animc_hold_lock_ready;
/* The rule for a client's own samples, set at arming. 1 'any': a unit with waiting listeners is held. 2
 * 'next', a comparison: only when one waits for the unit's next state. 3 'events': as 'any', and a unit whose
 * state machine takes events is held too. 0 'ends': the clock alone. */
static int animc_local_rule = 1;
