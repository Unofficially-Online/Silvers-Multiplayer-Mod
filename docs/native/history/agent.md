# Agent update: history

The module: `determinism/navigation/agent.h` (before the move `lockstep_agent.h`). Newest last.

## 2026-10-27: the whole update, not the steering
The pathing Agent update (`UpdatePathing`, called from the pathing manager's `UpdateBatch`) decides between a cheap
and a full update from its budget flag before `SteeringFlightControlModel::Update` runs. A bracket around the steering
alone could not make that earlier choice the same on every PC, so the bracket covers the complete Agent update. The
call is redirected by rewriting the 32-bit displacement of UpdateBatch's call into the thunk.

For a fixture ship (found by its saved ID, and its controller's state banks being this Agent's), the thread's random
state is set to a value keyed by tick, ship and call number for the update and put back after, also on an X4
exception (`__finally`, since 28 Oct). With `agent_full` the cheap flag is cleared, so fixture ships always get the
full update. Each call records the limits the update read before and after, the step and the thread's time.

An Agent that is not a fixture still opens an excluded request scope, so a nested Agent shadows its registered
parent's input provenance without making a fixture record.

## 2026-10-27: flight parameters once
`params_once` runs X4's flight-parameter refresh (`OnUpdateEngineParameters`) for each fixture ship once, at a fixed
point, instead of at a deadline left from the save. A hot joiner marks its fixture ships done without running it
(`params_keep`): the session ran it at tick 1, and the joiner's parameters arrive in the save.

## 2026-10-29: every ship and stock slots
Ships outside the fixture are keyed by their portable ID through the all-ships module (native_gate_actor_rng_all);
nested Agent updates continue the outer stream. A stock pilot slot's ship keeps its Agent, so a copied
PlayerController vtable is accepted as the controller.

## 2026-11-19: which ship made a call
`agent_current` names the Agent update the thread is in, so the path-transform rows name the ship that stepped.

## 2026-12-02: both X4 builds
The displacement is computed in the running build.
