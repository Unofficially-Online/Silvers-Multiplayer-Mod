/* HUD zone, part: the event handlers' state, C-owned with the handlers (c_kept.h) while the rest is in Rust.
 * Included by the umbrella at this spot. */

/* Where the manager is read (image+PHZ_MANAGER, a test's): a pointer to a pointer, which the Rust
 * state cannot spell yet (CORE-REQUESTS.md); set by phz_pins, read by the scope pass. */
static unsigned char **phz_manager_at;
/* The event handlers (slots 114/118): the vtables they are swapped in, X4's handler of each, the RNG word they hold. */
static void **phz_event_vtables[PHZ_VTABLES];
static void *phz_zone_original, *phz_section_original;
static uint64_t *(*phz_rng_word)(void);
static int phz_events_installed;
static volatile LONG
        phz_deferred; /* PHZ_DEFER_*: events client k did not run outside its scope, for the next pass */
static LONG64 phz_forced_pass =
        -(LONG64)PHZ_SECTION_PASSES; /* the pass of the last forced rescan on slot k's highway */
static volatile LONG64 phz_ev_zone, phz_ev_section, phz_ev_deferred, phz_ev_skipped, phz_ev_forced,
        phz_ev_rng;
