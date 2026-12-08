# Script RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/md/script_rng.h`. Newest last.

## 2026-10-28: per-script streams
A census showed that the simulation thread's RNG word (TLS slot 0 +0x318) is reseeded alike every frame, yet within a
frame two clients made different numbers of draws on it. The draws come from AI scripts and MD cues sharing that one
stream, so any difference in which scripts run, or in their order, shifts every later draw of every other script.

Every script entry on the simulation thread opens a scope. A keyed scope saves the caller's word, replaces it with
`lockstep_seed(domain + source, tick, owner, stream, ordinal, detail)` and restores it afterwards (also on an
exception). The key's inputs are portable only:
- AI owner: the saved ID of the context's entity (world identity map); with portable created IDs, the created ID of
  an entity made after the load, from the frame after its creation on.
- MD owner: the FNV-1a of the static cue's encoded path (cue_name.h).
- stream: the script name hash (AI) or the MD tag, the entry source, the program length.
- detail: the entry position (ExecState_Run), the run range (begin, end, mode), or the event keyword plus the saved
  ID of its first object argument.
- ordinal: the count of (owner, stream, detail) entries in this tick, so entries of one owner with different events
  or positions never share a rank.
Runtime IDs and pointers never enter a key; a pointer only decides nesting.

Nesting: an entry inside a keyed scope of the same native owner (its interrupt actions, its own event) continues that
stream: it is the same execution. A different known owner nested in a keyed scope (a child) gets its own key with
exactly the outermost formula and the shared per-tick ordinal, and the parent's word is restored after it. Keys are
therefore context-free: a parent's draws never depend on the scripts it triggered, and a child's stream depends
neither on which script triggered it nor on its rank among its parent's nested entries. That rank follows
pointer-ordered listener delivery and whichever script flushes deferred events, so a parent-derived child key would
bring back the order dependence this removes. The parent key is kept in the row only. An unknown owner never gets a
made-up key: it continues the current stream (outermost: natural, counted unkeyed; nested: counted nested_unkeyed),
and its known children are keyed normally.

Modes: 'key' reseeds and restores; 'observe' derives the same identities, keys and scopes without writing. Keyed
scopes keep order-independent per-tick sums of keys and draws, and, when the probe exports rows, bounded rows (seed,
exit word before the restore, generator steps between them).

## 2026-10-29: cost, created IDs, unportable owners
A scope cost about 30 times less after the fields were read directly under a guarded call instead of
ReadProcessMemory (4 ns instead of 250 ns), an AI context's identity and the runtime-to-saved IDs were cached with
validation, the ordinal table was cleared by epoch, and rows were written only when exported. None of this changes an
identity or a key. Entry and exit time are measured with the TSC and reported per tick.

Created objects are keyed by their created IDs (native_gate_portable_created). Options: 1 natural rows (outermost
unkeyed entries get rows with a census join key in their own domain, never written); 2 unportable keying (an AI
context without a saved or created ID is keyed with a marker owner, so its rank among this tick's unportable entries
decides: execution order instead of the natural word; that is every created object while portable keys are off, and
the creation frame of each one with them on, where for example an escape pod's first wait draws). Rows of boot phase 2
and mask rows the other client evicted are kept.

## The rows
Every census row carries caller= (the word at entry: for an outermost scope the natural word the scope replaced, for
a child its parent's stream) and why= (0 a portable owner, 2 an unportable owner keyed by option 2, else the reason a
natural row is unkeyed). A natural row (option 1) has state 5 and seed = the natural word; its key is a census join
key in its own domain and ordinal namespace, with the unportable marker as owner, and is never written. Option 2 is a
session default now (native_gate_script_rng_unmapped = 'key').

## 2026-10-30 and 2026-11-01: the Linux gate; cue names
The Linux gate shares this file through `SCRIPT_RNG_OWN_PLATFORM`. MD owners are named by the static cue's own fields.

## 2026-11-05: option 4 (trace)
A row also for each nested scope of the same script (its ranges and events inside its own slice), and on every row of
an execution or range the position at entry and leave and the range's bounds. Read only: no key, word or tally changes.

## 2026-11-09 and 2026-11-11: personal missions
An MD frame of a cue tree a slot owns, and an AI frame of a script X4 runs on a slot's own player or its ship computer,
run in that slot's scope (mission_owners.h).

## 2026-11-17: a table 16 times larger
A played session enters about 14,000 scopes in its first tick. A session whose whole universe was raised to high
attention entered 31,000 to 44,000 a tick in its first ticks, and 13,660 of them found the 16,384 slots full, ran on
the natural word and so drew by execution order. The table now has 262,144 slots and table_full is watched.

## 2026-12-02: both X4 builds
The vtables map to the hotfix build through the build table.
