# Snapshot fixture: history

How the battle snapshot's twelve fixture ships are found and bound. The module:
`src/native/engine/session/snapshot_fixture.h`. Oldest first.

## Explicit, bounded enrollment (27 Oct 2026)

Imported saved IDs select the twelve objects; their native type, macro and owner relationships are checked before
binding. Each actor must be imported once, found by its runtime ID, keyed by its saved ID, a ship (its class's
vtable) of the fixture's macro (the macro's name is a std::string at `+0x20`, length `+0x30`, capacity `+0x38`;
actors 1..6 are Argon S fighters, 7..12 Xenon S fighters). Its navigation controller (`+0x200`) must be a
NavigationController owned by the object, whose banks (`+0x30`) lie `0xad0` after its agent (`+0x40`) and whose agent
is owned by the object (`+0xef0`). A refusal names its check and the values read. The pathing bank phase is recorded
around the bind. A spline model the snapshot restored is kept during the preparation.

## Hot joins (1 Nov 2026)

A joiner binds at the session's tick T instead of tick 0: its import keyed every object of the join save by the
session's portable ID, so the fixture's saved IDs find the same twelve (X4 renumbers what it saves; the import maps it
back). Each actor is bound as the session's gate saw it at T, its "view" from the package:
- nav: a NavigationController with its agent (bound with the agent);
- drift: a LinearDecelerationController, which X4's death listener gives a destroyed ship (its wreck's drift) and
  which stays on the wreck after the drift ended (23 of 25 wrecks in one join save still carried it);
- bare: no controller (wrecks killed by a low-attention attack have no movement);
- other: any other controller, or a NavigationController that fails a check;
- lost: the bound object is no longer found as the fixture's ship.
The joiner refuses when its loaded actor's view differs from the session's. A first rule, "a wreck has no
controller", refused an actor that had died at tick 508 and kept its drift controller; the views replaced it.
A dead actor's agent updates no more, so drift and bare bind without one.

## Sessions without a fixture

Player sessions made by the launcher can run without fixture actors (`native_gate_snapshot_no_fixture`); battle
sessions and their tests keep the twelve.
