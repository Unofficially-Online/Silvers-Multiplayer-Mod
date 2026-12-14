# Portable wire: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/portable_wire.h` (was
`lockstep_portable_wire.h`). Newest last.

## 2026-10-27: the portable fixture line
A mixed session (Windows client in slot 1, Linux client in slot 2) was to compare a closed, command-free description
of the 12 fixture ships (portable_state) each tick, over a small protocol of its own: NGP v1. Messages are closed:
no commands, no engine access, no transport in this file. A packet's identity is a declaration only; the runner
verified native process IDs and artifacts separately. Accepting a message is never gameplay evidence.

## 2026-10-29: stopped
Native mixed attempts never got past frame zero (differing rotation coefficients, then refusals at startup or
import), and the line was stopped for lockstep. The relay later reused the NGPHELLO prefix for peer links with
another field list; nothing on the relay side speaks NGP v1 any more.
