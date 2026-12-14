/* Actor all, part: the module's types and constants; it defines no variable and no function.
 * Included first by actor_all.h. */

#define ACTOR_ALL_SHARDS 64u
#define ACTOR_ALL_ORDINALS 16384u
#define ACTOR_ALL_PROBES 64u
#define ACTOR_ALL_STEP_CAP 1024u
#define ACTOR_ALL_TIMED_MASK 15u
#ifndef ACTOR_ALL_AGENT_OBJECT
#define ACTOR_ALL_AGENT_OBJECT 0xef0
#endif
enum {
    ACTOR_ALL_SHIP,
    ACTOR_ALL_AGENT,
    ACTOR_ALL_FLIGHT,
    ACTOR_ALL_NAV,
    ACTOR_ALL_WEAPON,
    ACTOR_ALL_PATHS
};
enum {
    AA_KEYED,
    AA_NESTED,
    AA_UNMAPPED,
    AA_CREATED,
    AA_DRAWN,
    AA_DRAWS,
    AA_UNKNOWN,
    AA_KEYSET,
    AA_DRAWSET,
    AA_TIMED,
    AA_TICKS,
    AA_FIELDS
};
typedef struct {
    uint64_t v[ACTOR_ALL_PATHS][AA_FIELDS];
} __attribute__((aligned(64))) actor_all_shard;
typedef struct {
    uint64_t id;
    uint32_t path, count, epoch;
} actor_all_slot;
#define ACTOR_ALL_ROW_RING 16384u
typedef struct {
    uint64_t tick, id;
    uint32_t path, draws;
} actor_all_row_t;
typedef void (*actor_all_ship_fn)(void *);
typedef void (*actor_all_agent_fn)(void *, void *, float, double, unsigned char);
typedef void (*actor_all_flight_fn)(void *, void *, float, double, unsigned char, unsigned char);
typedef void (*actor_all_nav_fn)(void *, double);
