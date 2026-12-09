# Get-up diagnostic transport: history

Why a single X4 was stepped by a local coordinator, and what the transport checks. The module:
`diagnostics/traces/getup_diagnostic_transport.h` (old `lockstep_getup_diagnostic_transport.h`); its packets:
`diagnostics/transitions/getup_diagnostic_wire.h`.

## One native client (28 Oct 2026)

The get-up fixture (the player standing up from the seat, commanded at tick 30 of a 120-tick run) needed tracing on
one PC without a second X4. The transport reuses the joined gate and adds no hook. A Python coordinator
(`tools/dev/native_getup_diagnostic.py`, run by `tools/dev/run_native_getup_diagnostic.py`) answers each step on
local UDP: the client sends its held state (tick, game time, real time, digest and command) as an NGD packet and
waits for GO or STOP. The portable transport and this mode exclude each other; their admission and restore locks
also order a UI cancellation against a continuation.

The held state is read again every 100 ms while waiting and once more under the lock before a GO is accepted. It
must not change: the gate's patch words, the observers' failure counts, the table's loading word (the VBI table
`+0x130`), and the global game and real times. These are bounded guarded reads; they call no getter and take no
lease on an engine worker. Any change, a timeout, a closed window or a malformed reply stops the session with
reason 78.

After the stop, X4's frame runs once more and the client sends NGDDONE until the coordinator answers NGDCLOSED, for at
most 5 s. A stop ordered after a continuation was claimed may still be restoring, so the terminal waits for that
restore. The run passes only with 120 completed steps, 121 frame calls, every return seen, no unwind, every module
restored and the get-up ledger's one accepted call.

The same day local get-up permits were refused once the spline observer lost ownership of its site.

## After 29 Oct 2026

The gate moved to N clients and input wire 3 the next day. The transport still requires the two-client wire 2 and
the fixture's exact boot options, and its tools have not changed since 28 Oct.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of the get-up fixture and the
protocol-2 player probe (group 3 of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it
had one, stays reserved. The code is in the history before that commit.
