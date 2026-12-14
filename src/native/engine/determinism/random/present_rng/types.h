/* Present RNG, part: the module's constants and its row record; it defines no variable and no function.
 * Included first by present_rng.h. */

#define PRNG_STOP_REASON 251u
#define PRNG_ENTRIES 2u
#define PRNG_PAGE 0x1000u
#define PRNG_DOMAIN 0x58344c5052455345ULL /* "X4LPRESE" */

/* A ring. Kind 0: a swapped effect call that took runtime IDs, counted by route (shared: the session's list;
 * local: a client's own), with the first shared ID. Kind 1 (diagnostic, the trace window): every effect
 * call, swapped or not, with its scope, the low half of the word it found, and its draws. */
#define PRNG_ROWS 8192u
typedef struct {
    uint64_t tick, owner, first_shared;
    uint32_t site, ordinal, shared, local, kind, scope, swapped, found, draws;
} prng_row_t;

/* The runtime IDs taken inside the current effect call (simulation thread). */
typedef struct {
    int depth;
    uint32_t shared, local;
    uint64_t first;
} prng_effect_ids_t;
