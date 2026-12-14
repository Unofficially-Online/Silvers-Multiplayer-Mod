# Peer: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/peer.h` (was
`lockstep_peer.h`). Specification: docs/LOCKSTEP-NSLOT-WIRE.txt, PEER LINKS; Python reference and simulator:
tools/dev/native_gate_peer.py, native_gate_peer_sim.py; measurements: reports/LOCKSTEP-PEER-LINKS-20261101.txt.
Newest last.

## 2026-11-01: peer links over protocol 4
Extension 1 of protocol 4. Off unless gate.peer_links(m) was called before the gate started; then, with the protocol
4 window k >= 1 and k + m <= 8:
- a second UDP socket (the peer socket) says NGPHELLO to the relay until it answers with every client's peer address
  (NGPADDR, sent only once every client opted in) or refuses (NGPREFUSE: the session stays relay-only);
- every sealed proposal also goes once to each peer it can reach (NGPREC); a record sealed with t applies at
  T = t+1+k, as with the permit;
- F is the highest tick whose relay permit, and every earlier one, arrived. A tick T runs only when T <= F + m: on its
  relay permit, or without it on all N records of T-1-k (and F >= 1: the relay admitted tick 0 for everyone; never
  past the relay's last tick, which NGPADDR names: the session ends there);
- every relay permit is compared with the peer copies of its records, before or after its tick ran: a difference
  stops with 104, two different peer copies of one record with 108, another copy of a final permit with 103. The
  relay hears of it first (NGPFAIL) and stops everyone. Malformed, unauthenticated or unexpected peer datagrams are
  dropped, never fatal.
m = 0 exchanges and checks records but runs only on permits (a measurement). The relay stays the referee: digests,
clocks, timeouts and stops; a client never runs more than m ticks past it. The entry ring holds 32 apply ticks: a
live record is never more than 2k+m+3 <= 19 past F. Stop 105 was the Linux gate's own number, so equivocation took
108.

## 2026-11-01: the stubs and the real modules
The peer module was written beside the NAT traversal and the wire crypto and joined with them the same day, through
two interface tables. The stubs stay for sessions without the real modules and for tests: they reach every
advertised address and neither encrypt nor sign, so a forged record can then stop a session (the permit check) but
never be applied unnoticed.

NAT traversal (nat.h): gate.peer_links(m, P) with the relay's NGNAT rendezvous on UDP P and P+1 (the relay's
--rendezvous-port P). The sans-IO core runs on the peer socket itself, because hole punching needs the socket whose
mapping the rendezvous saw: datagrams starting NGNAT| are the core's, everything else the peer links'. A slot's route
is the core's DIRECT path (a nonce round trip over that address authenticated it); RELAY (no rendezvous, timeout, a
symmetric pair, a closed core) means unreachable, and that slot's records then come only with the permits. NGPADDR's
addresses are not used for routes then. Without P the stub routes to the addresses the relay saw (NGPADDR). The LAN
candidate is this host's address toward the relay with the peer socket's port; loopback candidates only with a
loopback relay (one machine). A refused start leaves the core closed: every pair RELAY.

Wire crypto (wire_crypto.h, layer 5): with gate.wire_crypto armed every record goes out sealed under this slot's
subkey of the group key from NGKEYS, signed with the player's session key (the same signature the relay checks on its
report), and only authentic records of the routed sender are taken; nothing is sent before the keys arrived and
nothing in the clear. A record authentic under the group key but with a wrong signature or field is counted as
forged and never applied.

## Not in netplay
Master relays cannot serve peer links (the relay command has no peer extension), so games started through the master
never turn them on; local relays configured with --peer-window (tests, measurements) do.
