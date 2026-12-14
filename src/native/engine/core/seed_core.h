/* Seed core: the mix function behind every keyed draw (RNG schema 2).
 * Each field of a key is mixed in on its own, so two fields can never alias each other.
 * Shared by the Windows and the Linux gate; seed.h builds the actor key on it.
 * Always on: a helper without a switch.
 * Limits: deterministic stream keying, not a cryptographic generator.
 * History: docs/native/history/seed_core.md */

#ifndef X4MP_RUST_SEED_CORE /* the C module; Rust: src/native/rust/engine */
/* Entry points (every keyed RNG module of both gates, any thread).
 *   lockstep_mix(x)                                           the SplitMix64 finalizer
 *   lockstep_seed(domain, tick, actor, stream, ordinal, detail)   one draw's seed
 *   LOCKSTEP_RNG_SCHEMA                                       the schema number the status rows report */

/* ---- Mix and seed ---- */

#include "core/seed_core/types.h"
static uint64_t lockstep_mix(uint64_t x) {
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
static uint64_t lockstep_seed(uint64_t domain, uint64_t tick, uint64_t actor, uint64_t stream,
                              uint64_t ordinal, uint64_t detail) {
    uint64_t x = lockstep_mix(0x58344c5345454432ULL ^ domain); /* the salt is the ASCII text "X4LSEED2" */
    x = lockstep_mix(x ^ tick);
    x = lockstep_mix(x ^ actor);
    x = lockstep_mix(x ^ stream);
    x = lockstep_mix(x ^ ordinal);
    return lockstep_mix(x ^ detail);
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/seed_core/rust_check.h"
#endif
#else
#include "core/seed_core/rust.h"
#endif
