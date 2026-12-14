# Boot RNG anchor: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/boot_rng_anchor.h`. Newest last.

## 2026-10-28: why it was tried
A census run showed that the UI thread's RNG word already differed between two clients when the first AI script
ran after the load, so every natural script draw after it diverged. Instead of keying each draw, the experiment
writes one seed into that word exactly once, at the first AI script entry on the UI thread during boot phase 2.
Later draws run naturally from the anchored word; nothing is restored. The word it replaced, the kind of entry and
the time since boot are kept as a receipt in the status row. Other threads' words and objects' own RNG states are
not touched.

## 2026-10-28: the entry mask
The mask chooses which entry anchors: bit 0 a script run, bit 1 an event handler, bit 2 an action. Anchored at the
first event, two clients still made 2448 and 2452 draws before the first action, so a single anchor did not hold the
streams together. An entry after load without an anchor counts as late: the anchor point was missed.

## Arming after a reload
The probe's configuration block runs again after a reload of the loading UI. Once armed, only that exact repeat
(same seed and mask) is accepted; a first arm after the load began is refused.

## Superseded
The keyed script RNG (`md/script_rng.h`, native_gate_script_rng with its boot scope) replaced this approach: every
draw is keyed by its owner, not by one shared word. The anchor is excluded from the session defaults, and the
script RNG refuses its boot scope while the anchor is armed.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
