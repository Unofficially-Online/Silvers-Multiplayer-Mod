/* Present RNG, part kept in C in both builds: SpawnEffect's handler, which passes its return address (the
 * effect's call site) to prng_effect_with; Rust has no return-address intrinsic (RESHAPE/CORE-REQUESTS.md
 * "present_rng"). */

static __attribute__((noinline)) uint64_t prng_effect(void *a1, void *a2, void *a3, void *a4, uint64_t a5,
                                                      uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9,
                                                      uint64_t a10) {
    return prng_effect_with((uintptr_t)__builtin_return_address(0), a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
}
