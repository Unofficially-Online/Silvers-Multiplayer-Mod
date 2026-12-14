# Transition watch: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/transitions/transition_watch.h` (part of the transition observer). Why the
transition observer got its own watch list, separate from the world trace's.

## A separate saved watch (27 Oct 2026)

At first the observer selected ships through the world trace's watches. The saved watch (schema 2) is its own list,
so the observer never aliases or rebinds the world trace's records. A manifest line is
`2|<16 hex saved ID>/<p or n>/<macro>/<owner>[;...]`, at most two ships in increasing ID order; `p` means the ship
starts under the player's controller (`U::PlayerController`), `n` under a navigation controller.

The configure happens at the load, on the UI thread, before boot phase 1, and only once the world identities are
installed and three pins hold: X4's registry Find, the Macro name getter (slot 18, a 5-byte function that returns
`+0x20`) and `U::Object::GetTrueOwner`. The macro and owner checks of `registry_native` read through those two.

Each watched ship is remembered when the load imports it (object and runtime ID only). Importing a watched ID twice,
an import outside boot phases 1..2 or after the bind, or two watches with one object or runtime ID, counts a
failure; any failure keeps the watch unbound.

## The bind (end of the load)

At boot phase 3, before the first step, on the main thread: each ship is read twice and both reads must agree, its
controller must be the one the manifest names and own its agent, the player flag must match `p`/`n`, and the
registry slot, macro and owner must still be the watch's. The two watches must differ in every identity. With the
prebind receipt on, the receipt must be complete first (see `transition_prebind.md`). A failed bind stops the
session with reason 74. The observer counts calls on an imported but not yet bound ship as `prebind` and never reads
them.

## Pointers are not references

The watch keeps raw pointers to the ship, controller and agent. They are private observations: nothing here holds
the objects alive, and every later read is guarded again (`transition_saved_guard`).

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
