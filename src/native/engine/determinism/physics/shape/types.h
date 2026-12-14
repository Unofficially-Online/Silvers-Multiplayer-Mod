/* Shape, part: the numbers and records tests and neighbours use (outside the Rust switch). */

#define SHAPE_ENTRY 0xbff80u
#define SHAPE_EXTRA_ROLES 15u /* Three known scenes, five native object layers. */
#define SHAPE_RECORDS (2u + SHAPE_EXTRA_ROLES)
typedef void (*shape_fn)(void *, unsigned char);
/* One keyed record's last update (per actor x record). */
typedef struct {
    uint64_t tick, calls, total_calls, time, due_before, due_after, native_due_after, rng_before, rng_after,
            init_total, last_init;
    unsigned flag, initialized, forced;
} shape_sample;
/* A holder made due once: (holder, its native ID). */
typedef struct {
    void *holder;
    uint64_t id;
} shape_holder_key;
/* A dock's extra record by role (scene x layer) and its BodyID. */
typedef struct {
    void *record;
    uint32_t body_id;
    unsigned replaced;
} shape_extra_identity;
#define SHAPE_LIFETIMES 256u
/* What a record held when last seen. */
typedef struct {
    void *record, *holder;
    uint32_t body_id;
    unsigned present;
    uint64_t holder_id;
} shape_identity;
/* One SHAPE_LIFETIME row: a record's identity before and after a change. */
typedef struct {
    uint64_t tick, ordinal, due_before;
    unsigned actor, which, seen, initialized;
    shape_identity before, after;
} shape_lifetime;
