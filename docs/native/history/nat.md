# NAT: history

What was found, and why the code is the way it is. The modules: `src/native/engine/core/net/nat.h`, `nat_net.h` and
`nat_portmap.h` (were `lockstep_nat*.h`). Design and measurements: reports/LOCKSTEP-NAT-TRAVERSAL-20261101.txt;
wire, keys and the reflector rules: tools/dev/native_gate_rendezvous.py. Newest last.

## 2026-11-01: direct player links, NAT traversal
The peer links send inputs directly between players. Most players sit behind NATs, so each client registers with
the relay's rendezvous ports (P and P+1), learns how its NAT maps and filters (open, endpoint-independent or
endpoint-dependent mapping; open or port-dependent filtering), exchanges candidates (LAN, mapped, public,
peer-reflexive) with each peer through the relay and punches with authenticated nonce probes. A pair that hole
punching cannot connect without port prediction (both mappings endpoint-dependent, or one endpoint-dependent against
port-dependent filtering) goes to the relay at once.

## Fail closed
Nothing runs unless a caller creates a core. A peer is DIRECT only after an authenticated nonce round trip over that
exact address; every other outcome (no rendezvous, unknown peer, timeout, symmetric pair, lost path, closed peer)
answers RELAY. The LAN candidate is published, and the relay passes it only to peers with the same public IP.

## 2026-11-01: port mapping
Besides hole punching, nat_net.h can ask the home router for a mapping (PCP, then NAT-PMP, then UPnP IGD), blocking
and bounded per method, from a worker thread before the link opens; the result goes into the core's `mapped`
candidate. The messages (nat_portmap.h) are encoders and strict parsers written from the RFCs and the UPnP IGD
service specification; every byte from the network is treated as untrusted and bounded. It was built and tested
against loopback fakes (tools/dev/nat_fake_gateway.py) and with a test tool, but never wired into the gate's peer
links, which drive the core on their own socket.
