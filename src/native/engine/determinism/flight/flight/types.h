/* Flight, part: the numbers, X4's function types and the records tests and neighbours use (outside the Rust
 * switch). spline.h uses flight_fn. */

/* ---- X4 facts ---- */

#define FLIGHT_ENTRY 0x2c4ea38u
#define FLIGHT_UPDATE X4_RVA_STEERING_FLIGHT_CONTROL_MODEL_STEP
#define FLIGHT_CTOR 0xec40c0u
typedef void (*flight_fn)(void *, void *, float, double, unsigned char, unsigned char);

/* ---- Fixture records ---- */

#define FLIGHT_OBSTACLES 64u
typedef struct {
    void *model, *agent;
    uint64_t tick, calls, cheap, applied_cheap, rng_before, rng_after;
    uint32_t dt, before[24], after[24];
    uint32_t model_before[0x3a0 / 4], agent_limits[0x60 / 4];
    /* Raw blocks with forces and control targets: local diagnostics, not portable hashes. */
    uint32_t slot_before[0x1a0 / 4], params_before[0x1a0 / 4];
    uint64_t avoidance_time[2];
    unsigned avoidance_count[2];
    uint32_t avoidance[2][FLIGHT_OBSTACLES][0x80 / 4];
    uint64_t behaviour_rva;
    void *initialized_model;
    uint64_t init_generation;
    /* The call's other inputs: the time argument, the thread's TLS game time and view, cheap and player. */
    uint64_t time_bits, tls_time;
    uint32_t tls_view;
    unsigned char last_cheap, last_player;
    /* The call's place among all Steering updates: the counter at entry and at exit, the thread, the read and
     * write bank selectors at entry, and the slot's offset from the Agent. */
    uint64_t seq_in, seq_out, slot_rel;
    uint32_t thread, bank_read, bank_write;
} flight_sample;

/* ---- Named faults ---- */

/* What the module could not do, named, so a stop with reason 55 has a row. */
enum {
    FLIGHT_FAULT_STALE_AGENT,
    FLIGHT_FAULT_STALE_MODEL,
    FLIGHT_FAULT_AVOIDANCE_BEFORE,
    FLIGHT_FAULT_AVOIDANCE_AFTER,
    FLIGHT_FAULT_CONSTRUCT,
    FLIGHT_FAULT_UNWIND,
    FLIGHT_FAULT_SITES
};
#define FLIGHT_FAULT_ROWS_PER_SITE 4u
#define FLIGHT_FAULT_RING (FLIGHT_FAULT_SITES * FLIGHT_FAULT_ROWS_PER_SITE)
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, other;
    unsigned site, actor, fatal;
} flight_fault_row_t;

/* ---- The constructor ---- */

/* The constructor's two random angles start at 0, straight ahead, on every PC: only the wander reads them. */
#define FLIGHT_WANDER X4_OFF_STEERING_FLIGHT_CONTROL_MODEL_WANDER_ANGLES
typedef float (*flight_random_fn)(uint64_t *, float);
typedef void *(*flight_ctor_fn)(void *, void *);
