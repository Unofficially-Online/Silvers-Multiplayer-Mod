# Adaptive: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/adaptive.h` and its Lua
part `core/net/lua/adaptive_lua.h` (were `lockstep_adaptive.h`, `lockstep_adaptive_lua.h`). Wire: docs/LOCKSTEP-NSLOT-WIRE.txt,
PROTOCOL 5 and FORWARDING; relay tools/dev/native_gate_adaptive.py. Newest last.

## 2026-11-01: protocol 5
The protocol 4 input wire, but the relay chooses the input lag. It pings every client while they wait at tick 0,
then announces the plan (entry 1: from proposal tick 0 the lag is L = k+1, the pilot delay P) in every permit before
the first gated step. Later entries ("from proposal tick c the lag is L") change it during a session, each announced
before any tick it changes was sealed. A proposal sealed with tick c applies at c+L(c); a larger lag leaves gap
permits without inputs, a smaller one by d makes the d ticks before c quiet (sealed empty, carried by no permit).
Each permit names the proposal tick it carries, so a client checks every permit against the agreed schedule:
nothing is lost, applied twice or applied before it was sealed, and a permit that disagrees stops the session.
`epoch` counts the schedule entries; a ping's held_us says how long it can have waited unread (0 when it arrived
during a blocking receive).

The Lua methods arm it before gate.start or gate.boot. Once started, a UI reload reruns the arming: only the same
maximum (and the same forwarding value) returns 1. After such a reload the probe re-arms the pilot records with the
plan's delay (gate.adaptive_plan); with the pilot modules in the unit the delay reported is the one they are armed
with now, which follows the step rate.

## 2026-12-03: forwarding (extension 2)
A client says so with NGFWDON beside its tick 0 report. A relay that forwards plans the lag from the slowest pair of
players through it, not from each one's round trip, and sends every report's proposal on at once (NGFWD). With a
fixed plan a client whose next permit has not come runs that tick on the copies when the tick is the apply tick of
the next source and at most m = W-k ticks past F, the newest tick whose permit (and every earlier one) arrived. The
permits still come and confirm every such tick: one that names other inputs stops the session (114), and so do two
different copies of one proposal (115). Gap ticks, a schedule change and a dropped slot's ticks run on permits only.

## 2026-12-06: forwarding window 16
W = k+m was 8. The permits confirm a tick only after every player's report went to the relay and back, so with 8 a
player more than eight steps of round trip away held everybody's steps: in the simulation pings of 20 and 250 ms gave
29 steps a second at 35 Hz, 20 and 200 ms 42 at 60 Hz. The relay now grants W up to 16 (NGFWDW) once every client
said it can; a relay or client of an older release knows neither and the window stays 8. W only says how far a client
may run ahead of the confirmations: the inputs of every tick, and so the world, are the same.

## Journal replay (test only)
With X4LAN_REPLAY_INPUTS=1 the relay serves every slot's proposals from a recorded session's journal, so this
client's own slot in a permit is the recorded player's proposal. The own-slot comparison (stop 56) is skipped and the
permit's blob applies; replay_own counts the permits whose own blob differed.

## 2026-12-06: rate entries
A permit may carry the relay's newest step-rate entry after the mask as <mask>~E.N.H (none before the first entry);
tick_rate.h checks it (stop 232). It is checked also on the permit of a tick run on forwarded copies: its first carrier
can come after such a tick, and its step lies at least TRATE_LEAD steps past that permit, more than the forwarding
window.

## The pilot delay
With the pilot modules in the unit (ADAPT_WITH_PILOT), the plan's pilot delay is adopted before the first gated step:
wire pilot records keep the plan's delay, so a later entry that would make a tick quiet stops with 194 (one of their
apply ticks would have no record). With native_gate_pilot_early the delay may equal the lag instead of exceeding it,
and an entry may change the delay with the lag ("follows"): from then on every record applies in the step its inputs
arrive in, and a record's delay is its proposal's lag. The client tells the relay so beside its tick 0 report
(NGEARLY, NGDELAY), also before the plan.

## 2026-12-18: peer-to-peer input paths (extension 3)
Owner, watching a three-player game whose relay ran on the host's PC: round trips 0.4, 179 and 114 ms, and the delay
covered the two joiners' pair through the host, (179+114)/2 = 147 ms. With gate.adaptive_forward(2) a client also sends
each sealed proposal straight to every other player that answers its probes, from a second UDP socket (the relay socket
is connected to the relay, so the system drops anything else sent to it), and keeps a direct copy as a forwarded one:
the first copy wins, the relay's wins a difference while no tick ran on it. Nothing else changes: a tick still runs on
copies only with every slot's copy within m ticks of F, and the permits confirm it. The relay plans from each pair's
best path, so the joiners' pair costs its direct path and the delay is then set by the slower joiner's leg to the host.
Wire: docs/LOCKSTEP-NSLOT-WIRE.txt P2P; relay part tools/dev/native_gate_p2p.py.
Later the same day, a drop's harvest (haves_answer.rs): a player whose link to the host alone was lost while its direct
links lived could have had ticks run on its direct copies past the relay's drop tick, and the permits then stopped the
session (114). Now the relay first asks the others for the copies of that player they hold (NGP2PHAVE / NGP2PHAD; the
gate answers from its run ring and its copies ring), forwards their union as its own and drops the player past it.
