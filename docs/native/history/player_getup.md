# Get-up fixture: history

What was found, and why the code is the way it is. The modules: `diagnostics/transitions/player_getup.h` (the ledger),
`player_getup_native.h` (the session binding and the view), `diagnostics/transitions/lua/player_getup_lua.h` (the Lua surface) and
`getup_diagnostic_wire.h` (the diagnostic's packets). Newest last.

## 28 Oct 2026: an exclusive opt-in GetUp fixture

The question was whether a native stand-up, X4's own public `GetUp` (9.00 0x1aba30), can be issued under lockstep
exactly once and accounted for. The fixture runs a fixed two-player session: 120 ticks at 60 Hz, the player's
stand-up word `87010000` admitted at tick 30, every other word `00000000`. The fixture save's player and ship have
the saved IDs 0x11e12 and 0xae79c, the ship is a scout (`ship_arg_s_scout_01_a_macro`).

Rules the ledger keeps:
- The claim is persisted before the public call is made. A failure of any kind poisons the fixture; a later retry
  cannot repair an uncertain request.
- The guard only reads the admitted batch and the identity; it never changes a controller and sets up no native
  lifetime lease.
- The call runs inside a scope (`pgetup_current`), so the player-origin ledger can tell its request apart
  (`getup_request_id`); an unwind out of GetUp is counted, not swallowed.
- A new Lua state may reattach during Load. Nothing is reset then: the first publication, the processed inputs and
  the already used claim stay.
- The evidence is fixed at 1/60 s, so configure refuses another tick rate.

## What the view checks

The state receipt (`PLAYER_GETUP_STATE_1`) is built from immutable transition receipts before the current controller
is read, so a replacement before the first UI view cannot hide the change. Phases: 0 nothing, 1 claimed, 2 accepted,
3 delivered, 4 the controller change published, 5 the flight-model dispatch seen. The publication must show the
player ship's controller going from PlayerController (vtable 0x2c39488) to a NavigationController (vtable 0x2c51158)
that owns the agent, and must be the only publication. A raw publication proves only that the controller change was
observed, not that the deferred flight-model change completed: phase 5 is that.

## The local diagnostic (diagnostic-getup-1)

A closed single-client protocol for the same run: the client sends its state each tick (`NGDSTATE`) and a terminal
packet (`NGDDONE`, echoed back as `NGDCLOSED`), and waits for `NGDGO` or `NGDSTOP`. The paired gate never accepts it.
It needs a fixed set of observers: serial order, saved IDs and the passive motion and AI observers
(`GD_OPTIONS`), and the spline hook owned by this gate. Expected terminal text is the immutable DONE with its tag
changed to CLOSED. An authenticated stale, future or malformed message is a refusal, never a permit.

## Since

The on-foot feature (`native_gate_pilot_foot` and its slot modules) made players stand up and walk in every session
without this fixture. The fixture stays for its Python and C tests; the session defaults list its keys as excluded.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
