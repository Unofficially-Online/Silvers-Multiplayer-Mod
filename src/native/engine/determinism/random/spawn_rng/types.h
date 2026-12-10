/* Spawn RNG, part: the entry, the thunk slot, the domain, the ring size, the stop reason, the modes and the
 * two records (determinism/random/spawn_rng.h). Both builds include it: the C module and the Rust shell; the
 * Linux gate (SPAWN_RNG_OWN_PLATFORM) brings its own entry. */

#ifndef SPAWN_RNG_OWN_PLATFORM
#define SPAWN_RNG_ENTRY 0xc841b0u
#define SPAWN_RNG_THUNK 3072u
#endif
#define SPAWN_RNG_DOMAIN 0x58344c5350574e31ULL /* "X4LSPWN1" */
#define SPAWN_RNG_RING 1024u
#define SPAWN_RNG_STOP_REASON 110u
enum {
    SPAWN_RNG_OBSERVE = 0,
    SPAWN_RNG_KEY = 1
};
typedef struct {
    uint64_t *word;
    uint64_t saved, state, key, entry, tick;
    unsigned phase, ui, active;
    uint64_t site;
    uint32_t chain[4];
    uintptr_t at;
} spawn_rng_scope;   /* site: Generate's return RVA; chain: the image frames above it */
typedef struct {
    uint64_t tick, state, key, caller, entry, exit;
    uint32_t draws, phase, ui, normal, mode;
    uint64_t site;
    uint32_t chain[4];
    uintptr_t at;
} spawn_rng_row_t;
