# Lookahead: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/lookahead.h` (was
`lockstep_lookahead.h`). Wire: docs/LOCKSTEP-NSLOT-WIRE.txt, LOOKAHEAD. Newest last.

## 2026-10-29: protocol 4
The protocol 3 input wire with a lookahead window of k ticks. The relay releases the permit for tick T once every
client reported tick T-1-k (tick 0 for T <= k+1), and that permit carries exactly the proposals sealed with the
reports of tick T-1-k (all empty for T <= k). A client thus runs at most k ticks ahead of the last tick every client
reported, and every input it applies at T arrived with the permit for T: it never guesses one. The relay still
compares each tick's digests, at most k ticks late.

Client window: the sealed reports of ticks completed-k..completed (each sent once when sealed and resent while
waiting, at most once per 100 ms) and the permits received for ticks completed+1..completed+1+k, read without
blocking every frame, so a relay stop is seen at once. The report ring holds k+1 consecutive ticks, so their slots
never collide. k = 0 is protocol 3 and never reaches this code. Fail closed: a permit beyond the window stops with
102, two different permits for one tick with 103, a permit returning a different local proposal with 56.

## 2026-11-01: wire crypto and peer links
With wire crypto every datagram goes through gate_wire_send / gate_wire_recv; its stop (106) ends the wait like any
other. Peer links hook in through peer_*; with them off every hook is a no-op and the window behaves exactly as
before. Protocol 5 (adaptive.h) has its own frame and no peer links.

## Drops (relay --stall-drop-ms)
Once the relay stood in for a stalled client, every permit whose proposals include its stand-ins carries the window
as k/<mask> (two lowercase hex digits, bit s-1) and that slot's blob empty. Taking such a permit notes the mask with
its proposal tick (pilot_drop_note: the slot's pilot records stop there and it goes neutral, the same tick on every
client). The mask never shrinks (103); a permit naming this client, or NGDROP|4, stops with 193 (the protocol 5
number); a mask with peer links is refused (102); with wire crypto the stand-in records carry a zero signature.
Without a drop nothing changes.

## Hot joiners
A joiner never sealed the reports before its admission tick, and until its handover its slot's blob is the relay's
stand-in (session/join/join.h, JOIN_UNSEALED_OK). Other gates define it as never.

## 2026-12-01: redundant reports
On internet links with loss, a new report goes out together with the report before it, so one lost datagram costs
no resend wait (100 ms). A copy of a report the relay has released already is a retransmission there, which it
answers with the permits that report released: a lost permit comes again one frame later too. The copies leave the
resend timer alone; the relay keeps the first copy and checks the others equal. Tests of exact datagram counts turn
the copies off.

## 2026-12-06: rate entries
A permit may carry the relay's newest step-rate entry after the window (and its mask) as ~E.N.H; it is checked
against the entries held (tick_rate.h, stop 232). Refused with peer links: they run past the permits.
