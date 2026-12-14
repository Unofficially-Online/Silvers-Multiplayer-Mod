# Portable transport: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/portable_transport.h`
(was `lockstep_portable_transport.h`). Newest last.

## 2026-10-27: Windows NGP transport
An explicit opt-in on the existing joined main barrier: no new engine hook, player command, state correction or Lua
polling transport. The first mixed-platform contract was the untouched saved fixture, so it refuses to combine with
any other diagnostic intervention: the boot options must be exactly the fixture's.

## Cancellation ordering
Cancellation may restore the owned hooks while an unlocked hold read runs. A failure is published only if it wins
the admission and stop lock. The diagnostic re-read of the held frame runs outside that lock; the lock only orders
this client's grant against its stop. Native producers are not excluded by it.

## 2026-10-29: stopped
The mixed line stopped (portable_wire.md). The code stayed wired into the gate's stop path, which the get-up
diagnostic transport shares: its locks and flags are read by core/gate.c's finish, session/leave.h and
session/seta.h.
