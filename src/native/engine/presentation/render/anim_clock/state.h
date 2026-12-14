/* Anim clock, part: the state every part shares (in Rust: the Rust state under these names; the kept C parts
 * keep their own: c_kept_advance.h, c_kept_catch_up.h, c_kept_install.h). */

/* presentation/render/anim_listeners.h: what a client draws samples it (render, camera, cache build) */
static unsigned animl_local_context(void);

/* ---- State ---- */

/* Installed and why not: UI thread at arming, the stop. */
static int animc_installed;
static const char *animc_why = "-", *animc_check_why = "-";
/* Counters of the status row: any sampler thread, interlocked. */
static volatile LONG64 animc_calls, animc_earlier, animc_later, animc_same, animc_native, animc_held,
        animc_local, animc_local_events, animc_events_passed;
static volatile LONG64 animc_catchups, animc_caught, animc_picks, animc_picks_local;
static volatile LONG64 animc_forwarded, animc_loops_skipped;
static unsigned (*animc_local_test)(void); /* tests: the context */
/* native_gate_anim_clock_present: the render pass inside a presentation scope is drawn too. */
static int animc_present_render;
/* The held samples' rows: the first of each (unit, end) pair with listeners waiting, at most ANIMC_HOLD_RING
 * a session (c_kept_advance.h writes them). */
static animc_hold_row *animc_hold_ring;
static volatile LONG64 animc_hold_rows;
/* The rule for a client's own samples, set at arming. 1 'any': a unit with waiting listeners is held. 2
 * 'next', a comparison: only when one waits for the unit's next state. 3 'events': as 'any', and a unit whose
 * state machine takes events is held too. 0 'ends': the clock alone. */
static int animc_local_rule = 1;
/* native_gate_anim_clock_rest: a sequence at rest, a SequenceControlUnit with no next state, is answered 0 at
 * once, and the answer is not kept in its cache, whoever samples. Which client drew the part before makes no
 * difference to the simulation's next sample. The flag is set from Lua; the count is interlocked. */
static int animc_rest;
static volatile LONG64 animc_rests;
/* The definitions rule 'events' has read: a hash by address under the SRW lock. */
static animc_definition_t animc_definitions[ANIMC_DEFINITIONS];
/* the slots in the order they were filled, for the rows */
static uint16_t animc_definition_order[ANIMC_DEFINITIONS];
static unsigned animc_definition_count;
static SRWLOCK animc_definitions_lock = SRWLOCK_INIT;
static unsigned char *(*animc_owner_test)(uint64_t id); /* tests: in place of the registry */
