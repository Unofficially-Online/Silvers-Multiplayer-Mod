/* Seed: the key of one keyed draw of a fixture or a ship.
 * Keyed RNG modules ask it for a draw's seed, so the same draw gets the same number on every PC.
 * It feeds the domain, tick, actor identity, stream, ordinal and detail into seed_core's mix.
 * Always on: a helper without a switch.
 * Limits: storage slots and X4's runtime IDs never enter the key; creation handles stay below 2^63.
 * History: docs/native/history/seed.md */

/* Entry points.
 *   actor_seed(domain, tick, actor, stream, ordinal, detail)   every keyed RNG module, on its drawing thread
 * Needs actor_rng_identity (the actor module, later in the unit) and core/seed_core.h. */

#include "core/seed_core.h"
static uint64_t actor_seed(uint64_t domain, uint64_t tick, unsigned actor, uint64_t stream, uint64_t ordinal,
                           uint64_t detail) {
    return lockstep_seed(domain, tick, actor_rng_identity(actor), stream, ordinal, detail);
}
