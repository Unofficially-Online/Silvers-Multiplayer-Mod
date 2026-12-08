# Economy load: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/random/economy_load.h` (before the move
`lockstep_economy_load.h`). Newest last.

## 30 Oct 2026: four clients parted after about 16,000 ticks

Several long four-client runs parted at ticks 16021..16140 (the relay saw it at 16073..16127). Until then all four
clients ran the same game: the frame word equal through tick 18000, every event delivery's draws equal until 16020.
A run with rows over every call of the lazy update and the script random rows showed it: at tick 15991 both
clients ran the same `find_trade_offer` under the same script key and called UpdateTradeOffers (0x4079e0) on the same
station with the same next-offer time. Client 1 went on into its economy update (0x431f90, bringing cargo up from
game time 538 to 540); client 2 returned there, because the station's next economy run (container +0xa38) was still
ahead. From then on each client ran a different set of stations' economy updates (two of them on client 2 alone at
16048), and their production cycles, trade offer draws and orders followed.

## Why: the save holds the last economy run only

`Container::Import` (U::Container vfunc568, 0x3f0530) reads the last run into +0xa40 and calls 0x430cc0 at 0x3f0d95,
which sets

    +0xa38 = last + base + spread - Random::FloatRange(thread word, 2 * spread)

from the global economy settings (`*0x6cf1538`, +0x5a38 and +0x5a40). Nothing encloses the import in a key, so the
draw takes the loading thread's natural word (thread record +0x318), which differs between processes: each client
gives every station its own first economy run, and nothing differs until the first of them comes due on one client
only, about 540 s after the load. The component import (0x8e2ec0) reads the component's ID (0x79f720, at 0x8e5685
and 0x8e578b) before it calls vfunc568 (at 0x8e6032), so the saved ID is in the identity map when the draw is made.

## The fix

The call at 0x3f0d95 goes through a stub (`jmp [rip]`) to `eco_entry`, which runs 0x430cc0 with the thread word set
to `lockstep_seed(ECO_DOMAIN, tick, saved ID, last run bits, 0, 0)` and puts the loading thread's word back
afterwards. A container without a saved ID is keyed by the count of such imports instead (the save is read in one
order) and counted (`unmapped=`). The caller reads no volatile register after the call before writing it (0x3f0d9a:
r8, edx, rcx), and 0x430cc0 keeps rbx, rdi and xmm6, so the stub carries nothing.

Status: calls, keyed, unmapped, other threads, draws, and two order-free sums two clients compare: `keyset` (the
keys) and `nextset` (saved ID and resulting +0xa38 of every container).

Fail closed (stop 177): no thread word, an unreadable container ID or schedule, an exception through the scope; the
site no longer ours, or a pinned byte changed (the call window, 0x430cc0, FloatRange). Written by compare-and-swap
at arming, before the snapshot load; checked every gate tick; restored at the stop.

It shipped off by default and is now a session default (`native_gate_economy_load_rng = true`, with the world
identities).
