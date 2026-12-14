# Wire: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/wire.h` (was
`lockstep_wire.h`). Protocols: docs/LOCKSTEP-NSLOT-WIRE.txt. Newest last.

## Protocol 2
An experimental protocol: one bounded opaque command per player and frame, two 8-hex commands. Their meaning and
ownership are checked by the fixture adapter, not here.

## Protocol 3: 2..8 clients
One opaque variable-length proposal per client and frame, 0..480 lowercase hex characters of whole bytes. The relay
returns every client's sealed proposal in slot order with the permit, so the blobs applied at a tick are identical on
every client. Blob meaning belongs to the adapter; the transport never interprets them. NGSTATE|3 with a maximal blob
is at most 647 bytes (NGSTATE|4 649); NGGO|3 for eight maximal blobs at most 3,910 bytes (NGGO|4 3,912). The
functions are inline so that wire-only test units can include the header without using protocol 3.

## Protocols 4 and 5: the window limits
Protocol 4 (lookahead.h) runs the protocol 3 input wire with a permit window of 1..8 ticks, the relay's
LOOKAHEAD_MAX. Relay forwarding (adaptive.h) runs a window of k+m ticks on forwarded copies, at most 16, the relay's
FORWARD_MAX.

## Hot joiners' own slot
A joiner's permits sealed before its handover carry the relay's stand-in in its own slot, not its proposal
(session/join/join.h, join_own). With the `gate_proposal_any` sentinel the own-slot comparison is skipped. It is a
writable array so that no compiler merges it with an empty string literal: a real empty proposal must still be
compared.
