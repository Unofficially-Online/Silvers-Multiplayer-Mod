# World wait rows: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/lua/world_wait_lua.h`. Newest last.

## 2026-10-27: four rows per restore
A finished restore is exported once, as four bounded rows: part 0 the identity and the outputs (RNG word, deadline,
wake flags and reason before and after), parts 1 and 2 the raw reads before and after (pointers, the expression
and timeout bytes, the loading phase), part 3 the saved identity after the call. Raw local pointers and bytes stay
apart from the portable saved identity and manifest data. Rows are read in order, each once.

## 2026-10-27: the RNG experiment's rows
One WORLD_WAIT_RNG row per event: whether it was configured and applied, the refusal bits, the seed, the words
before, inside and after the scope. Schema 2 adds the policy and the natural word after an observed restore.

## 2026-12-02: both X4 builds
The caller is printed image-relative.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
