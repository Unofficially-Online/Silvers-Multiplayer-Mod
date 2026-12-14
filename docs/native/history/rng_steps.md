# RNG steps: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/rng_steps.h`. Newest last.

## 2026-10-30: split out for the Linux gate
X4's thread generator is a PCG (Random::U64State). A keyed draw sets the thread's word to a key and lets X4 draw
from it, so the number of steps from the key to the exit word is the number of draws the call made. The counter
moved into its own file when the Linux gate's hazard region port needed the same count.
