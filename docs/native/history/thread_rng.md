# Thread RNG census: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/thread_rng.h`. Newest last.

## 28 Oct

Per-frame seeding covered only the simulation thread, while a census showed navigation refreshes landing on
different frames. To compare clients thread by thread, every thread's RNG word (TLS slot 0 `+0x318`, through the TEB's
TLS slot array at `+0x58`) is exported. Threads are labelled by their start address (an image RVA when inside X4,
else the low 16 bits with the top bit set) and creation time, because thread IDs differ per process. The same day the
threads were also labelled by their runnable class, and then by name: X4 names its threads (SetThreadDescription),
and the name pairs roles across processes.

## 2 Dec

The image-end test moved onto the build table (X4B / X4RB) for the X4 hotfix of 2 Dec.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
