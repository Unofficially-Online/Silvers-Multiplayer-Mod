# Sync view: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/sync_view.h` (was
`lockstep_sync_view.h`). See docs/NETPLAY.md "Sync view". Newest last.

## 2026-12-01: the relay's verdict on every PC
Once a second the relay tells every client the last tick whose reports it compared, the mismatch count, the first
differing tick, whether the digests differ now, every client's short digest of that tick, the round trips and the
window (`tools/dev/native_gate_relay.py --sync-status`; the launcher adds it for protocols 4 and 5). It is kept for
the in-session page and the overlay only: nothing of the simulation, the wire or the permits reads it. A missing or
malformed datagram changes nothing. Older gates ignore it as an unknown datagram (protocols 4 and 5).

Only digits, lowercase hex and the separators `| , : -` are taken; anything else, or a text of 400 bytes or more, is
counted as refused. The relay's later fields (how long the game waited for each slot, the step rate, slots busy in a
long step, the kick and restart words) are written in those characters, so the gate takes them unchanged and the page
reads them.
