# Seed core: history

The module: `src/native/engine/core/seed_core.h` (was `lockstep_seed_core.h`).

## Fixture RNG schema 2 (29 Oct 2026)
Each field of the key tuple is mixed separately. An earlier key XOR-packed the actor and the weapon slot into the same
high bits, and distinct native streams aliased each other. The mix is the SplitMix64 finalizer, seeded with the
ASCII salt "X4LSEED2".
