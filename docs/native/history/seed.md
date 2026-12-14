# Seed: history

The module: `src/native/engine/core/seed.h` (was `lockstep_seed.h`).

## RNG schema 2 (29 Oct 2026)
Schema 2 stays byte-identical for fixtures and dock anchors. Dynamic ships use their complete creation handle in a
disjoint high-bit namespace, so a created ship never shares a key with a fixture. Handles are bounded below 2^63.
Neither storage slots nor X4's runtime IDs enter the key: both differ per PC.
