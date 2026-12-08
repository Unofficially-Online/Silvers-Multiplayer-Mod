# Gate Lua wire: history

The module: `src/native/engine/core/gate_lua_wire.h` (was `lockstep_gate_lua_wire.h`).

## Proposal sealed by the report
Protocol 3's proposal blob is sealed by the tick's report exactly like the protocol 2 command. A nil blob uses the
one gate.propose staged for this tick, or the empty blob; an explicit blob must agree with a staged one. After the
report only the sealed blob passes.

## Peer links
gate.peer_links(m, P): window m = 0..8-k after gate.lookahead(k >= 1), -1 off. P is the relay's NGNAT rendezvous
port (the NAT traversal finds the routes), or 0 for the addresses the relay saw.

## Wire crypto
gate.wire_crypto takes the credential "x4c1:<relay key>:<slot psk>" after gate.wire(3, N) and gate.lookahead.
