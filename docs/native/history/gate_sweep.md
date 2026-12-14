# Gate sweep: history

The module: `determinism/navigation/gate_sweep.h` (before the move `lockstep_gate_sweep.h`). Newest last.

## 2026-12-01: an accelerator in travel mode
Measured with X4's own player: in travel mode at 1.6 km/s through an accelerator, no jump, with and without the ship
bodies module.

## 2026-12-03: player 2 could not use an accelerator
In a two-player game over the internet (0.25.1 on the hotfix build), player 2's travel drive started and was
disrupted three times at an accelerator with no sector change; at normal speed later the accelerator took the ship.

Why (X4 9.00 game data and image). A gate's trigger is a thin cylinder, the part `triggerpart_eventhorizon` of its
component: its collision mesh is a disc of radius 1577..1586 m and 50 m thick (z +-25) for the accelerators
(`props_gates_orb_accelerator_01/02`, `props_ter_accelerator_01`), 1761..1770 m and 52.6 m (z +-26.28) for the jump
gates (`props_anc_gate_01/02` of `props_gates_anc_gate(_anim)_macro`, `props_ter_gate_01`). X4 takes a ship through
when its body touches that disc in a physics step (Jolt sensor contact, CollisionEvent, TriggerObject slot 539, Gate
slot 1068, the gate pass). The step is discrete: a ship that moves farther in one step than the disc is thick plus
its own length is on one side at one step and on the other side at the next, and nothing touches. Stock X4 steps the
physics once per drawn frame (60 and more a second); a lockstep session steps it once per tick, 30 a second, so a ship
in travel mode (2 to 5 km/s, 70 to 170 m a step) flies through. The autopilot does not need the trigger (its path
posts the transition itself), nor does an NPC ship.

Measured (action tests at 150 ms, 9.00): alone in its sector a player's ship is taken at normal speed and in travel
mode at 2.2 km/s (73 m a step), jump gate and accelerator alike. With both players in the sector (both entered it in
the same tick) the hand passes of both players went through the gate's plane untouched: the trigger's body and the
ships' bodies were not in the same frame of the physics scene table (view_scenes: scene A's anchor moved only at the
next latch; a later change moved it at the sector question, which fixed the pass side by side, not yet a pass while
the other player waits beside the gate). Live on the hotfix: player 1 went through, player 2 never by hand. This
module takes such a ship through as well: it measures positions, not contacts.

## The sweep
The same on every client (simulation state only): each gate's frame update (Gate slot 674, a vtable entry swapped by
compare-and-swap) runs X4's first, then measures every latched view point's ship (every player's ship, slot 1's
included) in the gate's own frame (X4's GetTransformRelativeTo at the thread's game time). When the ship's centre was
outside the disc's slab on one side and is outside it on the other side now, with no gap in the gate's updates
between (one step through it in travel mode, or several inside it at normal speed), and the line between the two
outside points crosses the disc within its radius, the crossing is noted. X4's own trigger (Gate slot 1068, also
swapped: X4's first, then the mark) marks a crossing it took itself: a contact since the ship left the first side, or
until the hand-over. Three ticks later, on the frame thread at the gate tick (the crossings in the order of gate and
ship ID), a noted crossing that X4 did not take, whose ship is still in the gate's sector, is handed to X4's own Gate
slot 1068 for that ship: X4's checks and pass, as if the trigger had touched it. A ship that touched the disc at a
step is X4's; one that never touched it goes through as a finer step would have taken it. Gates of another component
(a moving ring: `props_ter_gate_02`) and every other class (highway gates) are X4's alone.

Pins (they refuse the arming): Gate slots 674 and 1068 (their vtable entries as X4's), the head of
GetTransformRelativeTo. Installed before the snapshot load; every gate tick checks the two entries (stop 229,
`why=entry_lost`); the stop restores them. Not covered: the Linux gate (no twin: a mixed session leaves this off).
