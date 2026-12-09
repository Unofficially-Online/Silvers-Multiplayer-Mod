/* Navigation upkeep, part: the X4 facts, the hook's type and the records the C neighbours, the tests and the
 * Rust port share (included first by the umbrella and by the Rust shell). */

/* ---- X4 facts ---- */

#define NAV_ENTRY 0x2c51260u
#define NAV_MOVE 0xea77f0u
typedef void (*nav_fn)(void *, double);

/* ---- Refresh cadence hooks (defined in determinism/navigation/nav_cadence.h) ---- */

/* Refresh cadence counters (determinism/navigation/nav_cadence.h); inert unless armed. */
typedef struct {
    double time, params, probe;
    unsigned char params_on, probe_on;
    unsigned valid;
} nav_cadence_sample;
static void nav_cadence_enter(const void *controller, double time, nav_cadence_sample *c);
static void nav_cadence_leave(const void *controller, const nav_cadence_sample *c, unsigned other,
                              unsigned actor);

/* ---- Samples ---- */

typedef struct {
    uint64_t tick, calls, time, deadline_before, deadline_after, rng_before, rng_after;
    unsigned initialized;
} nav_sample;
