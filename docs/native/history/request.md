# Request observer: history

What the velocity request observer recorded, why its rules are as they are, and how its entry came to carry the pilot
inputs. The modules: `diagnostics/traces/request.h` (old `lockstep_request.h`), its Lua rows
`diagnostics/traces/request_api.h` (old `lockstep_request_api.h`), the scope declaration
`diagnostics/traces/request_scope.h`, and the entry's dispatch and swap the pilot inputs own,
`players/input/request_entry.h`. Oldest first.

## The X4 mechanism

A ship's Steering step (`0xec7200`) sends its wanted velocities through `U::VelocityController` request
(`0xe5d380`: sub-object, value, axis, epsilon), six times, from six pinned call sites whose return addresses are
`0xec91cc`, `0xec91ee`, `0xec9210` (the angular controller at solver `+0x12cd0`, axes 0..2) and `0xec9230`,
`0xec9252`, `0xec9274` (the linear controller at solver `+0x6a00`). A request writes the controller's targets
(`+0x36d8`, three rounded and three plain values) and its two dirty flags (`+0x3840`, `+0x3848`).

## Observing the requests (27 Oct 2026)

Added to see exactly what the requests carry before any control was written. The entry's first five bytes
(`mov [rsp+8],rbx`) go to a trampoline (thunk slot 2496), and a jump to the dispatch slot 2528 replaces them. Each
request of a registered ship's step becomes a record: the tick, the ship's saved ID, the request's group and axis, its
value and epsilon, the targets and dirty flags before and after, the solver's state bytes and the two gain blocks
(`+0xa258`, `+0x16528`), the flight model's state, the Agent's limits (`+0x340`) and a few game configuration words
(the config at `0x6cf1538`, its `+0x5054` and `+0x5094`, and two configuration bytes). X4's original runs exactly
once, with all four arguments unchanged.

Each Agent update of a registered ship becomes a scope with a snapshot before and after: the Agent's two banks
(`+0xad0`, 0x340 bytes), its limits, its flight model and motion solver (`+0xf10`, `+0xf80`), and both path queues
(`+0x6a8` and `+0x6c0`, entries of 0x90 bytes). In the copies of the queues an entry's vtable becomes an RVA, its
runtime ID (`+0x10`) a saved ID, and its resource (`+0x18`) a present flag; the resource contents are never read, and
nothing here is evidence of a lease. The queue bounds are read again after the copy to catch a race, and the pathing
bank selectors (`0x38f4ee4`, `0x2f4b6f4`) twice.

Identity is strict. The ship's movement controller (`+0x200`) must name the ship (`+0x28`) and the Agent (`+0x40`),
the Agent's `+0xef0` the ship, no other actor may hold the same object, and the player's own observer object never
counts. A flight model of another class is not read as Steering. An unregistered Agent running inside a ship's update
opens its own scope and shadows the parent, so its requests are never filed under the ship. A request from any other
call site is counted as excluded, and the first such caller is kept per scope.

The same day: admission became atomic under one lock, which the restore closes before it checks the open count. The
restore never waits for a native call, and the trampoline stays resident. The Lua rows' hex output was bounded and
terminated. The shared thunks are sealed before the main hook is published.

## The Lua rows

`gate.player_request_enable()` installs at tick 1. `gate.player_request_event(0)` is the summary row (schema 2:
counts, failures, excluded, open, peak, restore state, and coverage flags that say what is not observed);
`gate.player_request_event(n)` one request with nine labelled hex blocks; `gate.player_request_scope(n, phase)` one
scope snapshot with five hex blocks. Identity pointers are never exported. The raw banks still hold X4 runtime
references and padding, and are labelled so. `tools/dev/native_gate_player.lua` logs the rows (scope rows in chunks),
and `tools/dev/native_request_evidence.py` checks them.

## The entry becomes the pilot inputs' (29 Oct 2026)

The lockstep piloting prototype drives one saved ship per slot by replacing only the value of the six Steering
requests. It reuses the observer's entry and thunk slot exclusively: `pilot_entry_owner` routes the dispatch to the
pilot inputs, and neither installs while the other owns the entry. No new thunk space, native call, order or
transform write was needed. The request pins now hash the Agent update's bytes as they were before the travel
snapshot's one-byte read patch, so they stay valid after it. Lockstep piloting (`native_gate_pilot_inputs`) later
became a session default, so the observer can no longer install in a session built on the defaults.

## The cost per agent (5 Dec 2026)

Stack samples of the pathing threads (14,400 steps) showed the MoveWorker waiting for X4's whole pathing pass (5.2 ms
a step), and a quarter of each pathing thread's agent updates going to the gate's own bookkeeping. One part was
`request_admit` taking one global lock exclusively, twice per agent, on all eight pathing threads, only to learn that
the observer was not installed. With `native_gate_path_lean` (a default) an uninstalled observer admits nothing
without the lock.

## Observer removed (8 Dec 2026)

The request observer (records, snapshots, scopes, the observe path and request_api.h) was removed with the cut of
the get-up fixture and the protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner).
What stays: request/entry.h (the patch site, its pins and the test emitter) and the dispatch, which now calls the
original through the trampoline, as the observer did when it was not armed. Boot option bit 52 is still accepted
and validated as before. The code is in the history before that commit.
