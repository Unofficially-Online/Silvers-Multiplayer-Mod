/* Ship, part: the vtable entries, X4's Move, its type and the fixture sample (determinism/random/ship.h).
 * Both builds include it: the C module and the Rust shell. */

/* The scope covers X4's own Move and its recursive child walk; it does not cover event delivery. */
#define SHIP_ENTRY 0x2b813c8u
#define SHIP_XL_ENTRY 0x2b9af98u
#define SHIP_MOVE X4_RVA_SHIP_MOVE
typedef void (*ship_fn)(void *);
typedef struct {
    uint64_t tick, calls, rng_before, rng_after;
} ship_sample;
#define SHIP_M_ENTRY 0x2b83950u
#define SHIP_L_ENTRY 0x2b9d508u
