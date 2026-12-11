/* Spline flight, part: the records, numbers and X4 facts (determinism/flight/spline.h); the C module and
 * the Rust shell include it, motion_watch and the tests use its records by name. */

#define SPLINE_ENTRY X4_RVA_SPLINE_FLIGHT_CONTROL_MODEL_VTABLE_UPDATE
#define SPLINE_UPDATE X4_RVA_SPLINE_FLIGHT_CONTROL_MODEL_UPDATE

/* One fixture ship's update: model, slot and flight parameters before [0] and after [1], and its pending
 * request. Raw bytes hold pointers: diagnostics, never portable hashes. Written on the pathing threads. */
typedef struct {
    uint64_t tick, calls, time, cheap, applied_cheap, player, waited;
    uint32_t dt, model[2][0x4b0 / 4], slot[2][0x1a0 / 4], params[0x1a0 / 4];
    uint64_t pending_count[2];
    uint32_t pending_status[2], pending_flags[2];
} spline_sample;

/* The bound of every spline update's wait, in ms (a fixture's own is 1000 ms). Set on the UI thread. */
#define SPLINE_JOIN_ALL_TIMEOUT 2000u

/* The front of a model's pending request deque, its status (0 pending, 1 published) and flags.
 * The update consumes the front request in the first update that finds it published. */
typedef struct {
    uint64_t count;
    uint32_t status, flags;
    unsigned char *front;
} spline_front_t;

/* The motion watch's request rows for watched ships (its hooks are defined in
 * diagnostics/watches/motion_watch.h): begin matches the model's agent, seen reads the front request the
 * update will see (after any join), end reads what the update left. */
typedef struct {
    unsigned slot;
    uint32_t count_in, status, flags, points, result, ordinal;
    unsigned char cheap, waited;
} spline_watch_t;
static int motion_spline_begin(void *model, unsigned char cheap, spline_watch_t *w);
static void motion_spline_seen(void *model, spline_watch_t *w);
static void motion_spline_end(void *model, spline_watch_t *w);
