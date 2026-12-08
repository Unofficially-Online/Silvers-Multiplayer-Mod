# Join pctl: history

Why a joiner copies X4's own PlayerController from the session. The module:
`src/native/engine/session/join/join_pctl.h`. Oldest first.

## The controller a load rebuilds (5 Nov 2026)

A load recreates the player ship's PlayerController (vtable `0x2c39488`) from `<movement class="player">`. Its
double quaternions start at (0, 0, 0, 1), and its transform copies, times, factors and step state are the load's
defaults, while the session's carry their history (the word list is `pjoin_pctl_offsets` in
`players/slots/pilot_join.h`).

In the step after the join, the controller's transform check (`0x1191740`) compares the incoming transform with its
stored previous one (`+0x220..+0x258`). On a mismatch it resets its history (`0x11914a0`): the elapsed times
`+0x3f0` and `+0x5c8` go to one step, and the cached rows are rebuilt from the load's quaternions. A late-join test
with the reference watch showed it. Inside the pilot window, where the resume carries the same words, slot 1's
controller was equal to the session's after the first step.

## How it works

The saver writes the package line `join_pctl = v1|<runtime ID of the controlled ship>|<the words, 16 hex digits
each, in pjoin_pctl_offsets order>`. At its admission (main thread) the joiner writes them into its own
PlayerController when that controls the same ship; the join keeps runtime IDs, so the IDs compare. It never
refuses a join; the status says what happened (`no_line`, `saver_none`, `shape`, `no_controller`, `other_ship`,
`written`).

## A join default

Measured neutral in the test that followed, it was still put into the join defaults (JOIN_DEFAULT_ON) with the other
admission opt-ins, so it is on in every play session with joinable slots.
